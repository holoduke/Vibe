// A place as it looks from far away: engine/sector_card.h (a card made of triangles, the same coarser, the file of cards).
#include "engine/globe.h"
#include "engine/resource.h"
#include "engine/sector_card.h"

#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <cmath>
#include <cstring>
#include <limits>

using namespace vibe;
namespace sc = vibe::sector_card;
namespace {
void quad(sc::Sheet& s, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d, glm::vec3 col, float light = 0.0f) { s.triangle(a, b, c, col, light); s.triangle(a, c, d, col, light); }
// A house: a flat red roof on white walls, one of them lit.
void house(sc::Sheet& s, glm::vec2 lo, glm::vec2 hi, float h) {
    const glm::vec3 red(0.5f, 0.05f, 0.04f), white(0.8f);
    quad(s, { lo.x, h, lo.y }, { hi.x, h, lo.y }, { hi.x, h, hi.y }, { lo.x, h, hi.y }, red);
    quad(s, { lo.x, 0, lo.y }, { hi.x, 0, lo.y }, { hi.x, h, lo.y }, { lo.x, h, lo.y }, white, 0.6f);
    quad(s, { lo.x, 0, hi.y }, { hi.x, 0, hi.y }, { hi.x, h, hi.y }, { lo.x, h, hi.y }, white);
    quad(s, { lo.x, 0, lo.y }, { lo.x, 0, hi.y }, { lo.x, h, hi.y }, { lo.x, h, lo.y }, white);
    quad(s, { hi.x, 0, lo.y }, { hi.x, 0, hi.y }, { hi.x, h, hi.y }, { hi.x, h, lo.y }, white);
}
double covered(const sc::Card& c) { double a = 0; for (const auto& q : c.cells) a += double(q.cover) / 255.0 * double(c.cell) * double(c.cell); return a; }
double lit(const sc::Card& c) { double a = 0; for (const auto& q : c.cells) a += double(q.light) * double(q.light) / 65025.0 * double(c.cell) * double(c.cell); return a; }
int highest(const sc::Card& c) { int h = 0; for (const auto& q : c.cells) h = std::max(h, int(q.high)); return h; }
sc::Card three_houses() {
    sc::Sheet s;
    house(s, { -40, -30 }, { -28, -20 }, 6.0f); house(s, { 10, 5 }, { 24, 15 }, 7.5f); house(s, { 30, 40 }, { 40, 52 }, 5.0f);
    sc::Card c = s.make();
    c.id = "three"; c.version = 2; c.y = 81.5f; c.G = globe::to_planet(globe::Chart{}, 30000.0, -12000.0);
    return c;
}
}  // namespace

TEST_CASE("place cards: a place from above is its roofs, its heights and its lights", "[sector][cards]") {
    const sc::Card c = three_houses();
    REQUIRE(c.nx > 4); REQUIRE(c.nz > 4);
    CHECK(c.nx <= sc::kSideMost);
    CHECK(std::abs(covered(c) - (120.0 + 140.0 + 120.0)) < 60.0);
    CHECK(std::abs(float(highest(c)) * c.step - 7.5f) < 0.3f);
    CHECK(lit(c) > 0.0);
    // a cell in the middle of the second house: red from above, white at its walls' side
    const auto cell = [&](float x, float z) { return c.at(int((x - c.x0) / c.cell), int((z - c.z0) / c.cell)); };
    const sc::Cell q = cell(17.0f, 10.0f);
    CHECK(q.cover == 255); CHECK(q.top[0] > 2 * q.top[1]);
    const sc::Cell w = cell(10.2f, 10.0f);
    CHECK(int(w.wall[0]) > 200); CHECK(int(w.wall[1]) > 200);
    CHECK(cell(-10.0f, 0.0f).cover == 0);
    CHECK(c.half() > 50.0f); CHECK(c.half() < 90.0f);
    CHECK(sc::Sheet{}.make().cells.empty());
}

TEST_CASE("place cards: coarser is the same place", "[sector][cards]") {
    sc::Card c = three_houses();
    const double a = covered(c), l = lit(c);
    const int h = highest(c);
    for (int k = 0; k < 3; ++k) {
        const sc::Card o = sc::coarser(c);
        CHECK(o.cell == 2.0f * c.cell); CHECK(o.nx == (c.nx + 1) / 2); CHECK(o.nz == (c.nz + 1) / 2);
        c = o;
        CHECK(std::abs(covered(c) - a) < 0.05 * a);
        CHECK(std::abs(lit(c) - l) < 0.15 * l + 0.5);
        CHECK(std::abs(highest(c) - h) <= 6);      // (a house stays a house: its height is not spread over the yard)
    }
}

TEST_CASE("place cards: the file, and what somebody may send instead", "[sector][cards]") {
    std::vector<sc::Card> in{ three_houses(), three_houses() }, out;
    in[1].id = "other";
    const std::string s = sc::write(in);
    std::string err;
    REQUIRE(sc::read(s, out, &err));
    REQUIRE(out.size() == 2);
    CHECK(out[1].id == "other"); CHECK(out[0].version == 2); CHECK(out[0].y == in[0].y); CHECK(out[0].G == in[0].G);
    CHECK(out[0].cells == in[0].cells); CHECK(out[1].nx == in[1].nx);
    // cut off anywhere, or with any byte changed: said no to, or read as a card within its bounds - never more
    for (size_t n = 0; n < s.size(); n += 7) { std::vector<sc::Card> v; CHECK_FALSE(sc::read(std::string_view(s).substr(0, n), v, &err)); CHECK(v.empty()); }
    for (size_t n = 0; n < s.size(); ++n) {
        std::string t = s; t[n] = char(t[n] ^ 0xFF);
        std::vector<sc::Card> v;
        if (!sc::read(t, v, nullptr)) continue;
        for (const sc::Card& c : v) if (c.nx > sc::kSideMost || c.nz > sc::kSideMost || c.cells.size() != size_t(c.nx) * size_t(c.nz) || !std::isfinite(c.half())) FAIL("a card out of bounds");
    }
    std::string many = "VCRD"; const uint32_t f = sc::kFormat, n = 0xFFFFFFFFu;
    many.append(reinterpret_cast<const char*>(&f), 4); many.append(reinterpret_cast<const char*>(&n), 4);
    CHECK_FALSE(sc::read(many, out, &err));
}

TEST_CASE("place cards: a place with roads of its own has one, its towers as high as they are", "[sector][cards][asset]") {
    sector_card::Card c; std::string err;
    REQUIRE(sector_card::of_package(std::string(VIBE_SOURCE_DIR) + "/assets/sectors/highmill", c, &err));
    CHECK(err.empty());
    int high = 0, lit = 0; for (const auto& q : c.cells) { high = std::max(high, int(q.high)); lit += q.high > 0 && q.light > 0; }
    CHECK(float(high) * c.step > 200.0f); CHECK(lit > 20);
}
TEST_CASE("place cards: the villages' own, made in passing", "[sector][cards]") {
    const res::Blob b = res::read("file:assets/kits/village/kit.txt");
    if (!b.ok) SKIP("run from the project's folder");
    const settlements::Kit kit = settlements::parse_kit(b.text());
    res::mount("village_kit", "assets/kits/village");
    constexpr float kWater = 20.9f;
    sc::KitPieces K;
    if (!sc::read_kit(kit, K)) SKIP("the kit's models are not here");
    int made = 0; double ms = 0.0, most = 0.0; size_t cells = 0;
    settlements::Village v;
    const auto t = [] { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count(); };
    for (int j = -6; j <= 6 && made < 12; ++j) for (int i = -6; i <= 6 && made < 12; ++i) {
        const glm::dvec3 G = globe::to_planet(globe::Chart{}, 19500.0 * i, 19500.0 * j);
        const sector::Id id = sector::cell_at(G, settlements::kLevel);
        if (!settlements::find(id, kWater, kit, v)) continue;
        sc::Card c;
        const double t0 = t();
        REQUIRE(sc::of_village(v, kit, K, c));
        const double d = t() - t0;
        ms += d; most = std::max(most, d); ++made;
        size_t full = 0; for (const auto& q : c.cells) full += q.cover ? 1 : 0;
        cells += full;
        CHECK(full > 40); CHECK(highest(c) * c.step > 4.0f); CHECK(highest(c) * c.step < 90.0f); CHECK(lit(c) > 1.0);
        CHECK(sc::write({ c }).size() < 40000);
    }
    INFO(made << " villages, " << ms / std::max(made, 1) << " ms each, " << most << " at most, " << cells / size_t(std::max(made, 1)) << " cells each");
    CHECK(made > 3);
    CHECK(ms / std::max(made, 1) < 60.0);
}
