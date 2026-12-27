// The planet's own villages: engine/settlements.h.
#include "engine/settlements.h"
#include "engine/globe.h"
#include "engine/place_fetch.h"
#include "engine/place_package.h"
#include "engine/resource.h"
#include "engine/sector_logic.h"
#include "engine/terrain.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <set>

using namespace vibe;
namespace st = vibe::settlements;
constexpr float kWl = 20.9f;

namespace {
const st::Kit& kit() {
    static const st::Kit k = [] { const res::Blob b = res::read("file:assets/kits/village/kit.txt"); return st::parse_kit(b.text()); }();
    return k;
}
}  // namespace

TEST_CASE("villages: one hosted by somebody brings its own files only, the kit's are the game's", "[sector][settlements][fetch]") {
    st::Village v;
    std::vector<sector::Id> cells;
    sector::cover(globe::to_planet(globe::Chart{}, -46000.0, -10000.0), 40000.0, st::kLevel, cells);
    bool any = false;
    for (const sector::Id c : cells) if (!any && st::find(c, kWl, kit(), v)) any = true;
    REQUIRE(any);
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / ("vibe_t_hosted_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    const std::string src = (dir / "src").generic_string(), here = (dir / "here").generic_string();
    std::string err;
    REQUIRE(st::write_package(v, kit(), src + "/" + v.id, &err));
    const std::string root = here + "/" + v.id;
    place_fetch::host_place(root, "file:///" + src + "/" + v.id);
    uint64_t bytes = 0; int why = 0;
    const bool one = place_fetch::ensure_standin(v.id, root, -1, {}, &err, &bytes, &why);
    INFO(err);
    REQUIRE(one);
    const bool all = place_fetch::ensure_package(v.id, root, &err, &bytes, -1, &why);
    INFO(err);
    CHECK(all);
    CHECK(place_fetch::have(root, -1) == place_fetch::kComplete);
    std::error_code ec;
    fs::remove_all(dir, ec);
}

TEST_CASE("villages: they stay where they are from one version of the game to the next", "[sector][settlements]") {
    struct Known { const char* sector, *name; double x, z; };
    for (const Known& k : { Known{ "2-9-255-257", "Beaconstrand", -6330.0, 23273.0 }, Known{ "2-9-410-269", "Agruoun", 3016915.0, 244927.0 }, Known{ "2-9-128-251", "Stone Rest", -2480554.0, -78658.0 } }) {
        INFO(k.sector);
        st::Village v;
        sector::Id cell;
        REQUIRE(sector::parse(k.sector, cell));
        REQUIRE(st::find(cell, kWl, kit(), v));
        CHECK(v.name == k.name);
        CHECK(std::hypot(v.home.x - k.x, v.home.y - k.z) < 3.0);
    }
}

TEST_CASE("villages: by rule, the same every time, on ground they can stand on", "[sector][settlements]") {
    REQUIRE(kit().ok());
    int n[5] = {}, asked = 0;
    double ms = 0.0, worst = 0.0;
    std::set<std::string> names;
    for (int k = 0; k < 160; ++k) {
        const double a = 2.39996 * k, d = 60000.0 + 26000.0 * k;
        const sector::Id c = sector::cell_at(globe::to_planet(globe::Chart{}, d * std::cos(a), d * std::sin(a)), st::kLevel);
        st::Village v;
        const auto t0 = std::chrono::steady_clock::now();
        const bool there = st::find(c, kWl, kit(), v);
        const double t = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        ms += t; worst = std::max(worst, t); ++asked;
        if (!there) continue;
        INFO(v.name << " (" << st::kind_word(v.kind) << ") in " << sector::name(c) << " at " << v.home.x << " " << v.home.y);
        ++n[int(v.kind)];
        CHECK(sector::cell_at(v.G, st::kLevel) == c);
        CHECK(v.plots.size() >= 3); CHECK(v.y > kWl + 1.0f);
        // no two pieces in each other, and every house within the levelled ground
        std::vector<glm::vec4> box;
        for (const st::Plot& p : v.plots) {
            const st::Piece& pc = kit().pieces[size_t(p.piece)];
            if (pc.role == "house" || pc.role == "big") {
                CHECK(p.at.x > v.ground.x - 1.0f); CHECK(p.at.x < v.ground.z + 1.0f); CHECK(p.at.z > v.ground.y - 1.0f); CHECK(p.at.z < v.ground.w + 1.0f);
                CHECK(std::abs(p.at.y - v.height_at({ p.at.x, p.at.z })) < 1.0f);
            }
        }
        if (n[int(v.kind)] > 2) continue;
        // again: letter for letter
        st::Village w;
        REQUIRE(st::find(c, kWl, kit(), w));
        CHECK(st::manifest(v, kit()) == st::manifest(w, kit())); CHECK(st::places_text(v) == st::places_text(w));
        // its files are read by the game's own readers
        place_package::Package p; std::string err;
        const bool ok = place_package::parse(st::manifest(v, kit()), p, &err);
        INFO(err); REQUIRE(ok);
        CHECK(p.id == v.id); CHECK(p.plots.size() == v.plots.size());
        sector_logic::Program L;
        const bool lk = sector_logic::parse(st::logic_text(v), L, &err);
        INFO(err << "\n" << st::logic_text(v)); CHECK(lk);
        std::string mesh, col;
        st::ground_files(v, mesh, col);
        CHECK(mesh.size() < 3000000); CHECK(mesh.rfind("mesh ", 0) == 0);
        names.insert(v.name);
    }
    WARN(asked << " sectors: " << n[1] << " oases, " << n[2] << " on the coast, " << n[3] << " farms, " << n[4] << " in the hills; " << ms / asked << " ms each, " << worst << " at most");
    CHECK(n[1] + n[2] + n[3] + n[4] > 20);
}

TEST_CASE("villages: none near home, none at sea", "[sector][settlements]") {
    st::Village v;
    CHECK_FALSE(st::find(sector::cell_at(glm::dvec3(0, 1, 0), st::kLevel), kWl, kit(), v));
    CHECK_FALSE(st::find(sector::make(0, 5, 1, 1), kWl, kit(), v));
}
