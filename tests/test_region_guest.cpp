// A place's own ground (engine/region_tile.h Guest, engine/region_make.h): the packed file, a shape made into tiles, the ground it adds, how far
// it may reach, and how it comes from a host.
#include "engine/place_fetch.h"
#include "engine/place_package.h"
#include "engine/region_make.h"
#include "engine/region_tile.h"
#include "engine/sector_check.h"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include "test_tmp.h"

#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>

using namespace vibe;
namespace fs = std::filesystem;

namespace {
const glm::dvec2 kAt(-23250.0, -2375.0);
glm::dvec3 planet(double e, double s) {
    const glm::dvec3 G = globe::to_planet(globe::Chart{}, kAt.x, kAt.y);
    const glm::dmat3 F = globe::frame_at(globe::Chart{}, kAt.x, kAt.y);
    return glm::normalize(G + (F[0] * e + F[2] * s) / globe::kR);
}
float hill(double u, double v) { const double r = std::hypot(u, v) / 260.0; return r < 1.0 ? float(40.0 * (1.0 - r) * (1.0 - r) * (1.0 + 2.0 * r)) : 0.0f; }
region::Store own(const std::vector<region::Guest>& g) {
    region::Store s;
    s.local_dir = s.cache_dir = "no/such/folder";
    s.guests = std::make_shared<const std::vector<region::Guest>>(g);
    return s;
}
region::Guest guest(const std::string& dir, const std::vector<std::string>& files, double reach) {
    region::Guest g{ "t", dir, globe::to_planet(globe::Chart{}, kAt.x, kAt.y), reach, {} };
    for (const std::string& f : files) { sector::Id id; REQUIRE(region::tile_of_file(f, id)); g.tiles.push_back({ id, f }); }
    return g;
}
// What the store's tile of one level adds at a point of the planet.
float at(const region::Store& s, glm::dvec3 G, int level) {
    glm::dvec2 q;
    region::Tile t;
    return s.load_tile(sector::cell_at(G, level, &q), t) ? region::sample_raw(t, float(q.x), float(q.y)) : 0.0f;
}
}  // namespace

TEST_CASE("height tile: packed, it reads back the same and is small; damaged or cut short it is refused", "[sector][region]") {
    region::Tile t(sector::cell_at(planet(0, 0), region::kTileLevel));
    for (int b = 0; b < region::kTileN; ++b) for (int a = 0; a < region::kTileN; ++a) t.at(a, b) = region::to_sample(30.0f * std::sin(float(a) * 0.02f) * std::cos(float(b) * 0.013f) + float((a * 31 + b * 17) % 5) * 0.03f, t.unit_m);
    t.at(0, 0) = -32767; t.at(1, 0) = 32767; t.at(512, 512) = -32767; t.joined = 5;
    const auto raw = region::encode(t), p = region::encode(t, true);
    region::Tile o;
    REQUIRE(region::decode(p.data(), p.size(), o));
    CHECK(o.h == t.h); CHECK(o.id == t.id); CHECK(o.joined == 5);
    CHECK(p.size() * 10 < raw.size() * 7);
    CHECK(region::encode(region::Tile(t.id), true).size() < 48);
    for (size_t cut : { size_t(0), size_t(31), size_t(32), p.size() / 2, p.size() - 1 }) CHECK_FALSE(region::decode(p.data(), cut, o));
    auto bad = p; bad[p.size() / 2] ^= 64;
    CHECK_FALSE(region::decode(bad.data(), bad.size(), o));
    // (cut short with a head that says so: the samples run out)
    auto brief = p; brief.resize(1032);
    uint32_t n = 1000, h = 2166136261u; for (size_t i = 32; i < brief.size(); ++i) { h ^= brief[i]; h *= 16777619u; }
    std::memcpy(&brief[24], &n, 4); std::memcpy(&brief[28], &h, 4);
    CHECK_FALSE(region::decode(brief.data(), brief.size(), o));
}

TEST_CASE("a place's own ground: a shape becomes tiles, near and far copies the same land, added to what is there", "[sector][region]") {
    const fs::path dir = vibe::test::tmp_path("ground_of_its_own");
    std::error_code ec; fs::remove_all(dir, ec); fs::create_directories(dir);
    std::string err;
    const auto files = region::make_ground(dir.string(), kAt, { 300.0, -200.0 }, 270.0, hill, &err);
    INFO(err);
    REQUIRE(files.size() >= 3);
    const region::Store s = own({ guest(dir.string(), files, 1500.0) });
    for (double e = 60.0; e < 540.0; e += 37.0) for (double n = -440.0; n < 40.0; n += 41.0) {
        const glm::dvec3 G = planet(e, n);
        const float want = hill(e - 300.0, n + 200.0);
        CHECK(at(s, G, 14) == Catch::Approx(want).margin(0.06));
        CHECK(at(s, G, 12) == Catch::Approx(want).margin(0.6));
        CHECK(at(s, G, 10) == Catch::Approx(want).margin(2.5));
    }
    CHECK(at(s, planet(0, 0), 14) == 0.0f);
    std::vector<sector::Id> listed;
    CHECK(s.load_index(sector::cell_at(planet(0, 0), region::kIndexLevel), listed));
    CHECK(listed.size() >= files.size() - 1);
    // two places on one tile: both are there
    const region::Store two = own({ guest(dir.string(), files, 1500.0), guest(dir.string(), files, 1500.0) });
    CHECK(at(two, planet(300, -200), 14) == Catch::Approx(80.0f).margin(0.1));
    // it speaks for the land round its middle only: past its reach its tiles are nothing
    const region::Store held = own({ guest(dir.string(), files, 300.0) });
    CHECK(at(held, planet(300, -200), 14) == 0.0f);
    CHECK(at(held, planet(300, -200), 12) == 0.0f);
    CHECK(at(held, planet(160, -100), 14) == Catch::Approx(hill(-140.0, 100.0)).margin(0.06));
}

TEST_CASE("a place's own ground: from a host the coarse copies come first, the fine ones when somebody is near; it is held to its circle", "[sector][region][fetch]") {
    const fs::path dir = vibe::test::tmp_path("ground_hosted");
    std::error_code ec; fs::remove_all(dir, ec); fs::create_directories(dir / "src/hill");
    const std::string src = (dir / "src/hill").generic_string(), root = (dir / "here/hill").generic_string();
    std::string err;
    const auto write = [&](const std::vector<std::string>& files) {
        std::ofstream p(src + "/place.pkg", std::ios::binary);
        p << "vibe-place 2\nid hill\nversion 1\nplaces hill.places\n";
        for (const std::string& f : files) p << "heights " << f << "\n";
        std::ofstream(src + "/hill.places", std::ios::binary) << "place hill\n  shape rect -23260 -2385 -23240 -2365\n  at -23250 80 -2375\n  ground flat 80 blend 30\n";
    };
    auto files = region::make_ground(src, kAt, { 300.0, -200.0 }, 270.0, hill, &err);
    REQUIRE(!files.empty());
    write(files);
    std::vector<std::string> said;
    const bool in = sector_check::folder(src, "hill", sector::cell_at(planet(0, 0), 9), said);
    for (const std::string& s : said) UNSCOPED_INFO(s);
    CHECK(in); CHECK(said.empty());
    place_fetch::host_place(root, "file:///" + src);
    uint64_t bytes = 0; int why = 0;
    REQUIRE(place_fetch::ensure_standin("hill", root, 1, {}, &err, &bytes, &why));
    int coarse = 0, fine = 0;
    for (const std::string& f : files) { sector::Id id; REQUIRE(region::tile_of_file(f, id)); const bool is = fs::exists(root + "/" + f); if (id.level() == 14) { CHECK_FALSE(is); ++fine; } else { CHECK(is); ++coarse; } }
    CHECK(coarse >= 2); CHECK(fine >= 1);
    REQUIRE(place_fetch::ensure_package("hill", root, &err, &bytes, 1, &why));
    for (const std::string& f : files) CHECK(fs::exists(root + "/" + f));
    // land too far off, and a file that is no height tile: it stays out
    write(region::make_ground(src, { kAt.x + 2600.0, kAt.y }, { 0.0, 0.0 }, 270.0, hill, &err));
    CHECK_FALSE(sector_check::folder(src, "hill", {}, said));
    files = region::make_ground(src, kAt, { 300.0, -200.0 }, 270.0, hill, &err);
    write(files);
    std::ofstream(src + "/" + files.back(), std::ios::binary) << "not a tile";
    CHECK_FALSE(sector_check::folder(src, "hill", {}, said));
}

TEST_CASE("height tiles: outside the box of what they hold nothing is read, and the ground is the same", "[sector][region]") {
    const fs::path dir = vibe::test::tmp_path("ground_box");
    std::error_code ec; fs::remove_all(dir, ec); fs::create_directories(dir);
    const auto files = region::make_ground(dir.string(), kAt, { 0.0, 0.0 }, 270.0, hill);
    REQUIRE(files.size() >= 3);
    const region::Store s = own({ guest(dir.string(), files, 1500.0) });
    const globe::Chart home;
    // the same tiles in two sets: as they are, and with their boxes measured
    region::ActiveSet a, b;
    int n = 0;
    for (const auto& q : s.guests->front().tiles) {
        auto t = std::make_shared<region::Tile>(), u = std::make_shared<region::Tile>();
        REQUIRE(s.load_tile(q.first, *t)); REQUIRE(s.load_tile(q.first, *u));
        u->measure();
        a.slot[n].tile = t; b.slot[n].tile = u; ++n;
    }
    a.update_fades(); b.update_fades();
    a.place_windows(home, 1, kAt); b.place_windows(home, 1, kAt);
    CHECK(b.bound_r < 700.0); CHECK(a.bound_r > 5000.0);
    int there = 0;
    for (int i = 0; i < 200; ++i) for (int j = 0; j < 200; ++j) {
        const double x = kAt.x + (i - 100) * 7.31, z = kAt.y + (j - 100) * 7.31;
        const float ha = a.delta_series(x, z), hb = b.delta_series(x, z);
        if (ha != hb) FAIL("at " << x << " " << z << ": " << ha << " and " << hb);
        there += ha != 0.0f;
    }
    CHECK(there > 1000);
    // what differs between two tiles
    region::Tile p(b.slot[0].tile->id), q(p.id);
    CHECK(region::differs(p, q)[1] < region::differs(p, q)[0]);
    q.at(100, 7) = 5; q.at(90, 300) = -5;
    CHECK(region::differs(p, q) == std::array<int, 4>{ 90, 100, 7, 300 });
    q.measure(); CHECK(q.reach() == std::array<int, 4>{ 89, 6, 101, 301 });
    p.measure(); CHECK(p.reach()[2] < p.reach()[0]);
}
