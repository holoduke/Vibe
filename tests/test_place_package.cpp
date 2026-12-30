// A place as a package of data (engine/place_package.h) read through the resource layer (engine/resource.h): the
// manifest, the seal (sizes and checksums), the URIs, the newest copy of an id, the fetcher's hook - and the proof:
// the demo pavilion, a package that lies OUTSIDE assets/ (tests/data/place_pkg), loads, checks and joins home's level.
#include "engine/place_package.h"
#include "engine/harbor_crane.h"
#include "engine/resource.h"
#include "engine/world_places.h"
#include "game/level.h"

#include "home_level.h"
#include <catch2/catch_test_macros.hpp>
#include "test_tmp.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

using namespace vibe;
namespace fs = std::filesystem;

namespace {
std::string tmp_dir(const char* name) {
    const fs::path p = vibe::test::tmp_path(std::string("pkg_test_") + name);      // (this process's own: test_tmp.h)
    std::error_code ec;
    fs::remove_all(p, ec);
    fs::create_directories(p);
    return p.generic_string();
}
void put(const std::string& path, const std::string& s) { std::ofstream f(path, std::ios::binary); f << s; }
std::string sum_line(const std::string& name, const std::string& s) {
    return "file " + name + " " + std::to_string(s.size()) + " " + res::hex64(res::fnv1a64(s.data(), s.size())) + "\n";
}
// A sealed package `id` of `version` in folder `dir` with one place at (x, 0, z).
void make_pkg(const std::string& dir, const std::string& id, int version, float x, float z) {
    fs::create_directories(dir);
    const std::string places = "place " + id + "\n  shape disc " + std::to_string(x) + " " + std::to_string(z) + " 20\n  at " + std::to_string(x) + " 0 " + std::to_string(z) + "\n";
    const std::string mesh = "mesh a.stone 1\n0 0 0 0 1 0 0 0\n1 0 0 0 1 0 1 0\n0 0 -1 0 1 0 0 1\n";
    const std::string col = "box -1 0 -1 1 2 1\nlight 0 3 0\n";
    put(dir + "/p.places", places); put(dir + "/m.mesh", mesh); put(dir + "/c.col", col);
    put(dir + "/place.pkg", "vibe-place 1\nid " + id + "\nversion " + std::to_string(version) + "\nplaces p.places\nmodel m.mesh\ncol c.col\n"
                            "material stone 7 1 1 1 tile 2\n" + sum_line("p.places", places) + sum_line("m.mesh", mesh) + sum_line("c.col", col));
}
}  // namespace

TEST_CASE("packages: the manifest, and what it refuses", "[package]") {
    place_package::Package p;
    std::string err;
    REQUIRE(place_package::parse("vibe-place 1\nid shop_a\nversion 3\nplaces a.places\nmodel m.mesh\nmodel n.mesh\ncol c.col\n"
                                 "material brick 4 1 0.9 0.8 tile 2 glow 0 0 0\nnav a.nav\n", p, &err));
    CHECK(p.id == "shop_a");
    CHECK(p.version == 3);
    CHECK(p.models.size() == 2);
    CHECK(!p.sealed());
    REQUIRE(p.material("brick"));
    CHECK(p.material("brick")->tex == 4);
    CHECK(p.material("brick")->tile == 2.0f);
    CHECK(p.uri("m.mesh") == "pkg:shop_a/m.mesh");
    CHECK(!place_package::parse("vibe-place 3\nid a\n", p, &err));                  // a newer format: refused, not guessed
    CHECK(err.find("newer") != std::string::npos);
    CHECK(!place_package::parse("id a\nvibe-place 1\n", p, &err));                  // the format first
    CHECK(!place_package::parse("vibe-place 1\nid a\nmodel ../../secret.mesh\n", p, &err));      // nothing outside its folder
    CHECK(!place_package::parse("vibe-place 1\nid a\nmodel c:/x.mesh\n", p, &err));
    CHECK(!place_package::parse("vibe-place 1\nid a\nspawn dragons\n", p, &err));   // unknown statements are refused
    CHECK(!place_package::parse("vibe-place 1\nid a\nmodel m.mesh\nfile x.col 3 0123456789abcdef\n", p, &err));      // sealed: m.mesh unlisted
    CHECK(!place_package::parse("vibe-place 1\nversion 2\n", p, &err));              // no id
}

TEST_CASE("packages: the light in the air over a city, and a part no ray meets", "[package]") {
    namespace pp = vibe::place_package;
    pp::Package p; std::string err;
    const std::string head = "vibe-place 2\nid lit\n";
    REQUIRE(pp::parse(head + "air 0 12 60 210 50 0.03 0.01 0.02\nair 130 40 -40 150 90 0 0.01 0.01\nmaterial hull -6 1 1 1 untraced\nmaterial wall -1 1 1 1\n", p, &err));
    REQUIRE(p.air.size() == 2);
    CHECK(p.air[0].at == glm::vec3(0, 12, 60)); CHECK(p.air[0].radius == 210.0f); CHECK(p.air[0].height == 50.0f); CHECK(p.air[1].colour.y == 0.01f);
    CHECK(p.material("", "hull")->untraced); CHECK_FALSE(p.material("", "wall")->untraced);
    std::string five = head;
    for (int i = 0; i < 5; ++i) five += "air 0 0 0 100 50 1 1 1\n";
    for (const std::string& s : { five, head + "air 0 0 0 100 50 1 1\n", head + "air 0 0 0 0 50 1 1 1\n", head + "air 0 0 0 100 50 -1 0 0\n" }) { pp::Package q; CHECK_FALSE(pp::parse(s, q, &err)); CHECK_FALSE(err.empty()); }
}

TEST_CASE("packages: a sealed package outside assets/ loads through pkg: URIs; a changed byte refuses it", "[package]") {
    const std::string d = tmp_dir("seal");
    make_pkg(d + "/kiosk", "kiosk", 1, 100.0f, 200.0f);
    place_package::Package p;
    std::string err;
    REQUIRE(place_package::load(d + "/kiosk", p, &err));
    CHECK(p.sealed());
    CHECK(res::mounted("kiosk") == d + "/kiosk");
    const res::Blob b = res::read("pkg:kiosk/c.col");
    REQUIRE(b.ok);
    CHECK(b.text().find("light 0 3 0") != std::string_view::npos);
    CHECK(place_package::level_text(p).find("place kiosk") != std::string::npos);
    {   // the model reads through the layer's path as every model does
        const auto groups = game::load_mesh_groups(res::resolve("pkg:kiosk/m.mesh").c_str());
        REQUIRE(groups.size() == 1);
        CHECK(groups[0].name == "a.stone");
        CHECK(groups[0].mesh.idx.size() == 3);
    }
    // one byte changed: the checksum refuses it (and the size, when it grows)
    put(d + "/kiosk/c.col", "box -1 0 -1 1 2 1\nlight 0 4 0\n");
    place_package::Package q;
    CHECK(!place_package::load(d + "/kiosk", q, &err));
    CHECK(err.find("checksum") != std::string::npos);
    put(d + "/kiosk/c.col", "box -1 0 -1 1 2 1\nlight 0 3 0\n# more\n");
    CHECK(!place_package::load(d + "/kiosk", q, &err));
    CHECK(err.find("bytes") != std::string::npos);
    fs::remove(d + "/kiosk/c.col");
    CHECK(!place_package::load(d + "/kiosk", q, &err));
    CHECK(err.find("not there") != std::string::npos);
}

TEST_CASE("packages: of two copies of one id the newer stands; the fetcher is asked once for what is missing", "[package]") {
    const std::string d = tmp_dir("discover");
    res::set_root("asset", d + "/assets");
    res::set_root("cache", d + "/cache");
    make_pkg(d + "/assets/places/hut", "hut", 1, 0.0f, 0.0f);          // shipped
    make_pkg(d + "/cache/places/hut", "hut", 2, 5.0f, 5.0f);           // fetched later, newer
    make_pkg(d + "/assets/places/mill", "mill", 4, 50.0f, 0.0f);
    make_pkg(d + "/cache/places/mill", "mill", 3, 60.0f, 0.0f);        // an older copy in the cache does not win
    const auto all = place_package::discover();
    REQUIRE(all.size() == 2);
    for (const auto& p : all) {
        if (p.id == "hut") { CHECK(p.version == 2); CHECK(res::mounted("hut") == d + "/cache/places/hut"); }
        if (p.id == "mill") { CHECK(p.version == 4); CHECK(res::mounted("mill") == d + "/assets/places/mill"); }
    }
    // A server client: told the URI of a file that is wanted and missing, once; it puts it where resolve looks.
    std::vector<std::string> asked;
    res::set_fetch([&](const std::string& uri) {
        asked.push_back(uri);
        fs::create_directories(d + "/cache/places/tower");
        put(d + "/cache/places/tower/place.pkg", "vibe-place 1\nid tower\nversion 1\n");
    });
    CHECK(res::resolve("cache:places/tower/place.pkg").empty());       // not there: asked for
    CHECK(res::resolve("cache:places/tower/place.pkg") == d + "/cache/places/tower/place.pkg");      // there now
    CHECK(res::resolve("cache:places/nothing.txt").empty());
    CHECK(res::resolve("cache:places/nothing.txt").empty());
    CHECK(asked.size() == 2);                                           // once per URI
    res::set_fetch(nullptr);
    res::forget_asked();
    res::set_root("asset", "");
    res::set_root("cache", "");
}

TEST_CASE("packages: the demo pavilion outside assets/ is whole and joins home's level", "[package]") {
    const std::string dir = VIBE_SOURCE_DIR "/tests/data/place_pkg/pavilion";
    REQUIRE(place_package::folders(VIBE_SOURCE_DIR "/tests/data/place_pkg").size() == 1);
    place_package::Package p;
    std::string err;
    const bool loaded = place_package::load(dir, p, &err);       // (tools/place_pkg/make_demo.pl writes it; its checksums are in place.pkg)
    INFO(err);
    REQUIRE(loaded);
    CHECK(p.sealed());
    std::stringstream ss(test::home_level_text());
    places::Registry R;
    REQUIRE(R.parse(ss.str() + "\n" + place_package::level_text(p), &err));
    const places::Place* pl = R.find("demo_pavilion");
    REQUIRE(pl);
    CHECK(pl->has_at);
    CHECK(R.blocked(R.layer("trees"), pl->at.x, pl->at.z));             // its claims: no trees on it
    const auto groups = game::load_mesh_groups(res::resolve(p.uri("pavilion.mesh")).c_str());
    CHECK(groups.size() == 12);
    for (const auto& g : groups) {
        const size_t dot = g.name.find('.');
        REQUIRE(dot != std::string::npos);
        CHECK(p.material(g.name.substr(dot + 1)) != nullptr);          // every group has its material in the manifest
    }
    // the shader's cells hold every ground shape with the pavilion's
    places::GpuGround gs;
    R.fill_gpu_grid(gs, glm::vec2(0.0f));
    CHECK(gs.left_out == 0); CHECK(gs.dropped == 0);
}

TEST_CASE("resources: asset: finds the shipped files, file: and plain paths are as they are", "[package]") {
    CHECK(res::exists("asset:world/home.places"));
    CHECK(!res::read("asset:world/home.places").text().empty());
    CHECK(res::where("file:x/y.txt") == "x/y.txt");
    CHECK(res::where("some/path.txt") == "some/path.txt");
    CHECK(res::where("pkg:not_mounted/a.txt").empty());
    uint64_t v = 0;
    CHECK(res::parse_hex64(res::hex64(0xcbf29ce484222325ull), v));
    CHECK(v == 0xcbf29ce484222325ull);
    CHECK(res::fnv1a64("", 0) == 14695981039346656037ull);
    CHECK(res::fnv1a64("a", 1) == 0xaf63dc4c8601ec8cull);      // (the published test vector)
}

TEST_CASE("packages: a sidecar's lamp inside - all round, or a spot with its axis and cone", "[package]") {
    place_package::RoomLamp L;
    REQUIRE(place_package::parse_lightin("lightin 1 2 3", L));
    CHECK(L.pos == glm::vec3(1.0f, 2.0f, 3.0f)); CHECK(L.strength == 0.8f); CHECK(!L.spot());
    REQUIRE(place_package::parse_lightin("lightin 1 2 3 1.5", L));
    CHECK(L.strength == 1.5f); CHECK(!L.spot());
    REQUIRE(place_package::parse_lightin("lightin -4 7.4 35 2.0 spot 0 -2 0 10 25", L));
    CHECK(L.spot()); CHECK(L.strength == 2.0f);
    CHECK(L.dir.y == -1.0f);                                         // (made unit)
    CHECK(std::abs(L.cos_inner - std::cos(glm::radians(10.0f))) < 1e-5f);
    CHECK(std::abs(L.cos_outer - std::cos(glm::radians(25.0f))) < 1e-5f);
    CHECK(L.cos_inner > L.cos_outer);
    // refused: a spot aimed nowhere, inner over outer, a cone of 90 degrees or more, a `spot` half written, junk after it
    CHECK(!place_package::parse_lightin("lightin 0 0 0 1 spot 0 0 0 10 20", L));
    CHECK(!place_package::parse_lightin("lightin 0 0 0 1 spot 0 -1 0 30 20", L));
    CHECK(!place_package::parse_lightin("lightin 0 0 0 1 spot 0 -1 0 10 90", L));
    CHECK(!place_package::parse_lightin("lightin 0 0 0 1 spot 0 -1 0", L));
    CHECK(!place_package::parse_lightin("lightin 0 0 0 1 spot 0 -1 0 10 20 x", L));
    CHECK(!place_package::parse_lightin("light 0 0 0", L));
    // a window's sky light: a sprite, or - `sky cast` - a lamp with a shadow; `cast` belongs to `sky` only
    REQUIRE(place_package::parse_lightin("lightin 0 3 0 1 spot 0 -1 0 10 20 sky", L));
    CHECK(L.sky); CHECK(!L.cast);
    REQUIRE(place_package::parse_lightin("lightin 0 3 0 1 spot 0 -1 0 10 20 sky cast", L));
    CHECK(L.sky); CHECK(L.cast);
    CHECK(!place_package::parse_lightin("lightin 0 3 0 1 spot 0 -1 0 10 20 cast", L));
    CHECK(!place_package::parse_lightin("lightin 0 3 0 1 spot 0 -1 0 10 20 night cast", L));
    // `night` (2026-12-13): off by day, after the strength and the spot or alone
    REQUIRE(place_package::parse_lightin("lightin 1 2 3", L)); CHECK(!L.night_only);
    REQUIRE(place_package::parse_lightin("lightin 1 2 3 0.9 night", L)); CHECK(L.night_only); CHECK(L.strength == 0.9f);
    REQUIRE(place_package::parse_lightin("lightin 1 2 3 night", L)); CHECK(L.night_only); CHECK(L.strength == 0.8f);
    CHECK(L.reach == 0.f);
    REQUIRE(place_package::parse_lightin("lightin 1 14 3 2 spot 8 -4 0 18 42 night reach 57", L));
    CHECK(L.night_only);
    CHECK(L.reach == 57.f); CHECK(!L.warm);
    REQUIRE(place_package::parse_lightin("lightin 1 14 3 2 spot 0 1 0 18 42 night reach 57 warm", L)); CHECK(L.warm); CHECK(L.reach == 57.f);
    CHECK_FALSE(place_package::parse_lightin("lightin 1 14 3 2 spot 0 1 0 18 42 night warm", L));      // (`warm` is a floodlight's)
    // `colour` (2026-12-29): a neon sign's light on the street; `glow` makes it a sprite without a shadow; the next lamp is plain again
    REQUIRE(place_package::parse_lightin("lightin 0 6 0 1.3 spot 0 -1 0 30 70 night reach 24 colour 1 0.1 0.45", L)); CHECK(L.colour == glm::vec3(1.0f, 0.1f, 0.45f)); CHECK(L.warm); CHECK_FALSE(L.glow);
    REQUIRE(place_package::parse_lightin("lightin 0 6 0 1.3 spot 0 -1 0 30 70 night reach 24 colour 0.1 0.8 1 glow", L)); CHECK(L.glow); CHECK(L.reach == 24.f);
    REQUIRE(place_package::parse_lightin("lightin 1 2 3", L)); CHECK(L.colour == glm::vec3(1.0f)); CHECK_FALSE(L.glow); CHECK(L.film == -1);
    // `glow film <n>`: in the colours of what a screen shows; the next lamp has none
    REQUIRE(place_package::parse_lightin("lightin 0 6 0 5 spot 0 -1 0 34 84 night reach 60 colour 4 4 4 glow film 3", L)); CHECK(L.glow); CHECK(L.film == 3); CHECK(L.colour == glm::vec3(4.0f));
    REQUIRE(place_package::parse_lightin("lightin 0 6 0 5 spot 0 -1 0 34 84 night reach 60 colour 4 4 4 glow", L)); CHECK(L.film == -1);
    CHECK_FALSE(place_package::parse_lightin("lightin 0 6 0 5 spot 0 -1 0 34 84 night reach 60 colour 4 4 4 glow film", L));
    CHECK_FALSE(place_package::parse_lightin("lightin 0 6 0 5 spot 0 -1 0 34 84 night reach 60 colour 4 4 4 glow film -1", L));
    CHECK_FALSE(place_package::parse_lightin("lightin 0 6 0 1 spot 0 -1 0 30 70 night reach 24 colour 1 0.1", L));
    CHECK_FALSE(place_package::parse_lightin("lightin 0 6 0 1 spot 0 -1 0 30 70 night reach 24 colour 1 -0.1 0", L));
    CHECK_FALSE(place_package::parse_lightin("lightin 0 6 0 1 spot 0 -1 0 30 70 night reach 24 colour 9 1 1", L));
    CHECK_FALSE(place_package::parse_lightin("lightin 0 6 0 1 spot 0 -1 0 30 70 night reach 24 colour 1 1 1 glowing", L));
    CHECK_FALSE(place_package::parse_lightin("lightin 0 12 0 night reach 57", L));
    CHECK_FALSE(place_package::parse_lightin("lightin 0 12 0 spot 1 -1 0 15 38 night reach -4", L));
    CHECK_FALSE(place_package::parse_lightin("lightin 0 12 0 spot 1 -1 0 15 38 night reach 999", L));
    REQUIRE(place_package::parse_lightin("lightin 1 2 3 1 spot 0 -1 0 20 40 night", L)); CHECK(L.night_only); CHECK(L.spot());
    CHECK(!place_package::parse_lightin("lightin 1 2 3 1 nightly", L));
    CHECK(!place_package::parse_lightin("lightin 1 2 3 1 night x", L));
    // `sky` (2026-12-14, "towerlight"): a window's sky light - a spot only, never with `night`
    REQUIRE(place_package::parse_lightin("lightin 1 2 3 2 spot 0.3 -0.6 0.8 40 80 sky", L)); CHECK(L.sky); CHECK(!L.night_only); CHECK(L.spot());
    REQUIRE(place_package::parse_lightin("lightin 1 2 3 1 spot 0 -1 0 20 40", L)); CHECK(!L.sky);
    CHECK(!place_package::parse_lightin("lightin 1 2 3 2 sky", L));
    CHECK(!place_package::parse_lightin("lightin 1 2 3 2 spot 0 -1 0 20 40 night sky", L));
    CHECK(!place_package::parse_lightin("lightin 1 2 3 2 spot 0 -1 0 20 40 skyward", L));
    // `wash`: a cove's light sprite - a spot only, alone
    REQUIRE(place_package::parse_lightin("lightin 1 2 3 0.3 spot 0 0.6 0.8 60 85 wash", L)); CHECK(L.wash); CHECK(!L.sky); CHECK(!L.night_only);
    CHECK(!place_package::parse_lightin("lightin 1 2 3 0.3 wash", L));
    CHECK(!place_package::parse_lightin("lightin 1 2 3 0.3 spot 0 1 0 60 85 sky wash", L));
}

// WHAT THE CHAPEL NEEDED OF THE FORMAT (2026-12-10): a material's `relief` / `ssdm` (a stone wall's depth - every
// package's surfaces were flat), and a place that stands on the level's STORED heights (`ground stored blend <m>`:
// its outline is levelled in the height map, nothing is laid over the formula; `at <x> stored <z>`: it stands there).
TEST_CASE("packages: a material's relief, and a place on the level's stored heights", "[package][places]") {
    place_package::Package p;
    std::string err;
    REQUIRE(place_package::parse("vibe-place 2\nid stone_hut\nversion 1\nstream main hut.mesh read 400 free 500\nlevel near draw main:*\n"
                                 "material stone 1 0.9 0.9 0.8 tile 4.5 relief 0.75\nmaterial brick 43 1 1 1 ssdm 0.02\nmaterial paint -1 0.5 0.5 0.5\n", p, &err));
    REQUIRE(p.material("stone") != nullptr);
    CHECK(p.material("stone")->relief == 0.75f);
    CHECK(p.material("stone")->ssdm == 0.0f);
    CHECK(p.material("brick")->ssdm == 0.02f);
    CHECK(p.material("paint")->relief == 0.0f);                    // not given: flat, as every package was
    CHECK_FALSE(place_package::parse("vibe-place 2\nid a\nmaterial stone 1 1 1 1 relief 1.5\n", p, &err));      // a depth is 0 .. 1
    CHECK_FALSE(place_package::parse("vibe-place 2\nid a\nmaterial stone 1 1 1 1 ssdm\n", p, &err));

    places::Registry R;
    REQUIRE(R.parse("place hut\n shape rect 30 110 50 124\n at 40 stored 117\n ground stored blend 9\nplace other\n shape rect 500 500 520 520\n at 510 12.5 510\n ground flat 12.5 blend 6\n", &err));
    const places::Place* hut = R.find("hut");
    REQUIRE(hut != nullptr);
    CHECK(hut->has_at);
    CHECK(hut->at_stored);
    CHECK(hut->at.x == 40.0f);
    CHECK(hut->at.z == 117.0f);
    CHECK(hut->stored_blend == 9.0f);
    CHECK(R.stamps().size() == 1);                                 // the note lays NO shape over the formula: only `other`'s terrace
    CHECK(R.ground(77.0f, 40.0f, 117.0f) == 77.0f);                // ... the formula's ground there is as it was
    const places::Place* other = R.find("other");
    REQUIRE(other != nullptr);
    CHECK_FALSE(other->at_stored);
    CHECK(other->at.y == 12.5f);
    CHECK(other->stored_blend == 0.0f);
    places::Registry B;
    CHECK_FALSE(B.parse("place a\n shape rect 0 0 1 1\n ground stored blend 0\n", &err));       // a blend is metres
    CHECK_FALSE(B.parse("place a\n shape rect 0 0 1 1\n ground stored 9\n", &err));
    CHECK_FALSE(B.parse("place a\n shape rect 0 0 1 1\n at 1 high 2\n", &err));                 // a height, or `stored`
    CHECK_FALSE(B.parse("place a\n shape rect 0 0 1 1\n ground stored blend 9 west 3\n", &err));
}

// THE CHAPEL IS A PACKAGE (levels/city/places/chapel): its manifest reads, its stone has the relief the code gave it, its
// place stands on the stored heights where the code's pad was, and its sidecar holds the colliders the code typed in.
TEST_CASE("packages: the chapel is a place package on the home tile's stored heights", "[package][places]") {
    place_package::Package p;
    std::string err;
    REQUIRE(place_package::load(VIBE_SOURCE_DIR "/levels/city/places/chapel", p, &err, true));
    INFO(err);
    CHECK(p.id == "chapel");
    CHECK(p.streamed());
    REQUIRE(p.levels.size() == 2);
    REQUIRE(p.material("stone") != nullptr);
    CHECK(p.material("stone")->relief == 0.75f);
    CHECK(p.material("trim")->relief == 0.10f);
    CHECK(p.material("floor")->relief == 0.30f);
    CHECK(p.material("stone")->tex == 1);
    CHECK(std::abs(p.material("stone")->tile - 1.0f / 0.22f) < 1e-4f);
    CHECK(p.material("flame")->full);
    // every group of its model has a material line
    for (const game::MeshGroup& g : game::load_mesh_groups(VIBE_SOURCE_DIR "/levels/city/places/chapel/church.mesh")) { INFO(g.name); CHECK(p.material(g.name) != nullptr); }
    places::Registry R;
    REQUIRE(R.parse(place_package::level_text(p), &err));
    const places::Place* pl = R.find("chapel");
    REQUIRE(pl != nullptr);
    CHECK(pl->at_stored);
    CHECK(pl->stored_blend == 9.0f);
    CHECK(pl->shape == places::Shape::Rect);
    // (the pad the code cut: its middle (42.7, 118.8), half-sizes 9 x 5.5)
    CHECK(std::abs(0.5f * (pl->a.x + pl->a.z) - 42.7f) < 1e-3f);
    CHECK(std::abs(0.5f * (pl->a.y + pl->a.w) - 118.8f) < 1e-3f);
    CHECK(std::abs(0.5f * (pl->a.z - pl->a.x) - 9.0f) < 1e-3f);
    CHECK(std::abs(0.5f * (pl->a.w - pl->a.y) - 5.5f) < 1e-3f);
    const res::Blob col = res::read("file:" VIBE_SOURCE_DIR "/levels/city/places/chapel/chapel.col");
    REQUIRE(col.ok);
    int boxes = 0;
    for (size_t a = 0; a < col.text().size();) { if (col.text().compare(a, 4, "box ") == 0) ++boxes; const size_t e = col.text().find('\n', a); if (e == std::string_view::npos) break; a = e + 1; }
    CHECK(boxes == 14);
}

TEST_CASE("Harbor transfer clears the stacks and keeps the spreader attached", "[place][harbor]") {
    using namespace harbor_crane;
    CHECK(pose(0).lift == 0.f);
    CHECK(std::abs(pose(30).lift - .39f) < .001f);
    CHECK(std::abs(pose(30).travel + 19.95f) < .001f);
    CHECK(pose(60).travel == 0.f);
    for (int i = 0; i <= 600; ++i) {
        const auto p = pose(i * .1f);
        if (p.travel < 0 && p.travel > -19.95f) CHECK(p.lift > 3.19f);
        const float bottom = 18.f - (18.f - 10.48f) * cable_scale(p);
        CHECK(std::abs(bottom - 10.48f - p.lift) < .001f);
    }
}

TEST_CASE("a newer copy of a shipped place answers for all of its files", "[package][sources]") {
    const std::string d = test::tmp_path("newer_copy").generic_string();
    std::filesystem::create_directories(d);
    { std::ofstream f(d + "/people.nav"); f << "node a 0 0 0\n"; }
    const std::string was = res::mounted("hospital");
    res::mount("hospital", d);
    CHECK(res::resolve("assets/places/hospital/people.nav") == d + "/people.nav");
    CHECK(res::resolve("asset:places/hospital/people.nav") == d + "/people.nav");
    CHECK(res::where("assets/places/hospital/place.pkg").find(d) == std::string::npos);      // (what the copy lacks stays the game's)
    CHECK(res::where("asset:places") .find(d) == std::string::npos);
    if (was.empty()) res::unmount("hospital"); else res::mount("hospital", was);
    CHECK(res::where("assets/places/hospital/people.nav").find(d) == std::string::npos);
    std::error_code ec; std::filesystem::remove_all(d, ec);
}

TEST_CASE("packages: what a place sounds like - points, a line, hours, and lines that are refused", "[package][sound]") {
    const auto read = [](const std::string& l, place_package::Package& p, std::string& e) { return place_package::parse("vibe-place 2\nid s\n" + l + "\n", p, &e); };
    place_package::Package p; std::string err;
    REQUIRE(read("sound a.ogg at 1 2 3 at 10 2 3 level 0.4 full 3 hear 30 tone 900 hours 18 2 round # a bar\nsound a.ogg along 0 0 0  10 0 0  10 0 10 level 0.2", p, err));
    REQUIRE(p.sounds.size() == 2);
    const place_package::Sound& a = p.sounds[0]; const place_package::Sound& b = p.sounds[1];
    CHECK((a.at.size() == 2 && !a.line && a.round && !b.round && a.level == 0.4f && a.full == 3.0f && a.hear == 30.0f && a.tone == 900.0f));
    CHECK((a.on(23.0f) && a.on(1.0f) && !a.on(12.0f) && b.on(12.0f)));
    CHECK(a.nearest({ 9.0f, 0.0f, 3.0f }) == glm::vec3(10.0f, 2.0f, 3.0f));
    CHECK((b.line && b.at.size() == 3 && b.level == 0.2f));
    CHECK(b.nearest({ 4.0f, 7.0f, -3.0f }) == glm::vec3(4.0f, 0.0f, 0.0f));
    CHECK(b.nearest({ 30.0f, 0.0f, 5.0f }) == glm::vec3(10.0f, 0.0f, 5.0f));
    const auto named = p.named_files();
    CHECK(std::count(named.begin(), named.end(), "a.ogg") == 1);      // (one file, two places)
    CHECK(p.is_model("a.ogg"));                                       // (fetched when somebody comes near)
    for (const char* l : { "sound", "sound a.ogg", "sound ../a.ogg at 1 2 3", "sound a.ogg at 1 2", "sound a.ogg at 1 2 x", "sound a.ogg along 1 2 3", "sound a.ogg at 1 2 3 along 1 2 3 4 5 6",
                           "sound a.ogg at 1 2 3 level 9", "sound a.ogg at 1 2 3 hear nan", "sound a.ogg at 1 2 3 hear 9000", "sound a.ogg at 1 2 3 hours 5", "sound a.ogg at 1 2 3 loud" }) {
        INFO(l); place_package::Package q; CHECK_FALSE(read(l, q, err));
    }
}
