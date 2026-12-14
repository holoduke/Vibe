// CAR DEFORMATION, the crumple field (2026-12-03; src/engine/car_deform.h and its use in car_damage.h).
// A box-shaped saloon's skin - points every 10 cm - struck where a crash strikes it.
#include "engine/car_damage.h"
#include "engine/car_deform.h"
#include "engine/car_inner_parts.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include <glm/geometric.hpp>

#include <cmath>
#include <vector>

using namespace vibe;
using namespace vibe::car_deform;

namespace {
std::vector<glm::vec3> skin() {
    std::vector<glm::vec3> p;
    for (int k = 0; k <= 44; ++k) {
        const float z = -2.2f + 0.1f * float(k), top = z < -0.8f ? 0.95f : z > 1.4f ? 1.0f : 1.45f;
        for (int i = 0; i <= 18; ++i) p.push_back({ -0.9f + 0.1f * float(i), top, z });
        for (float y = 0.2f; y <= top + 1e-4f; y += 0.1f) { p.push_back({ -0.9f, y, z }); p.push_back({ 0.9f, y, z }); }
        if (k == 0 || k == 44)
            for (int i = 1; i < 18; ++i) for (float y = 0.2f; y <= top + 1e-4f; y += 0.1f) p.push_back({ -0.9f + 0.1f * float(i), y, z });
    }
    return p;
}
const glm::vec3 kHip(-0.37f, 0.48f, 0.05f);
Cell cell() { return cell_from(kHip, 0.9f, 1.45f, 2.2f); }
float wall_dent(float closing) { return car_damage::kDentShare * crush_depth(closing, 1.0f); }      // (a mark's dent for one blow)
car_damage::Pieces pieces() {
    car_damage::Pieces pc;
    pc.wheel[0] = { -0.78f, 0.34f, -1.4f }; pc.wheel[1] = { 0.78f, 0.34f, -1.4f };
    pc.wheel[2] = { -0.78f, 0.34f, 1.4f }; pc.wheel[3] = { 0.78f, 0.34f, 1.4f };
    pc.wheel_r = 0.33f;
    return pc;
}
car_damage::State state() {
    const auto p = skin();
    car_damage::State s;
    s.reset(car_damage::build_cage(p.data(), p.size(), glm::vec3(-0.9f, 0.2f, -2.2f), glm::vec3(0.9f, 1.45f, 2.2f)));
    s.cell = cell();
    return s;
}
// every point of the skin where the damage puts it (the marks' part only: no cage frames given)
std::vector<glm::vec3> bent(const car_damage::State& s) {
    std::vector<glm::vec3> out;
    const std::vector<car_damage::Frame> none;
    for (const glm::vec3& p : skin()) {
        glm::vec3 op, on; float sc;
        car_damage::deform(s, none, none, car_damage::Bind{}, p, glm::vec3(0.0f, 1.0f, 0.0f), op, on, sc);
        out.push_back(op);
    }
    return out;
}
}  // namespace

TEST_CASE("the falloff is 1 at the middle, 0 at the reach, smooth, and never rises with distance", "[deform]") {
    CHECK(falloff(0.0f, 0.5f) == Catch::Approx(1.0f));
    CHECK(falloff(0.5f, 0.5f) == 0.0f);
    CHECK(falloff(0.7f, 0.5f) == 0.0f);
    float prev = 1.0f;
    for (float d = 0.0f; d <= 0.5f; d += 0.005f) { const float f = falloff(d, 0.5f); CHECK(f <= prev + 1e-6f); CHECK(prev - f < 0.03f); prev = f; }
    CHECK(falloff(0.495f, 0.5f) < 0.002f);                  // (no step at the rim)
}

TEST_CASE("the depth of a crush grows with the speed: 30, 60, 100 km/h", "[deform]") {
    const float d30 = crush_depth(30.0f / 3.6f, 1.0f), d60 = crush_depth(60.0f / 3.6f, 1.0f), d100 = crush_depth(100.0f / 3.6f, 1.0f);
    CHECK(d30 == Catch::Approx(0.106f).margin(0.01f));
    CHECK(d60 == Catch::Approx(0.246f).margin(0.01f));
    CHECK(d100 == Catch::Approx(0.433f).margin(0.01f));
    CHECK(crush_depth(1.5f, 1.0f) == 0.0f);                 // a touch: nothing
    CHECK(crush_depth(200.0f, 1.0f) == Catch::Approx(kMaxCrush));
    CHECK(crush_depth(60.0f / 3.6f, 2.0f) == Catch::Approx(0.5f * d60));      // a truck: half
    CHECK(crush_radius(100.0f / 3.6f) > crush_radius(30.0f / 3.6f));
    // two cars of one mass meeting at 20 m/s leave as much in the wreckage as one into a wall at 10 m/s twice over
    CHECK(crash_energy(1500.0f, 1500.0f, 20.0f) == Catch::Approx(0.5f * 750.0f * 400.0f));
    CHECK(closing_of(crash_energy(1500.0f, 1e9f, 15.0f), 1500.0f) == Catch::Approx(15.0f).margin(0.01f));     // a wall: all of it
}

TEST_CASE("an impact moves the skin along the blow, most where it landed, nothing beyond its reach", "[deform]") {
    Impact m; m.p = { 0.0f, 0.6f, -2.2f }; m.dir = { 0.0f, 0.0f, 1.0f }; m.depth = 0.25f; m.radius = 0.8f; m.seed = 5;
    const glm::vec3 at = displace(m, m.p);
    CHECK(at.z == Catch::Approx(0.25f).margin(0.02f));      // (a little of the folds even at the middle)
    CHECK(std::abs(at.x) + std::abs(at.y) < 0.02f);
    float most = 0.0f;
    for (const glm::vec3& p : skin()) {
        const glm::vec3 d = displace(m, p);
        most = std::max(most, glm::length(d));
        if (glm::distance(p, m.p) > m.radius / 0.75f + 1e-3f) CHECK(glm::length(d) == 0.0f);
        CHECK(glm::dot(d, m.dir) > -0.25f * 0.3f);         // (a fold may stand out a little; nothing is pulled out by more)
    }
    CHECK(most < 0.25f * (1.0f + kFoldShare * 3.0f));
    // smooth: two points a centimetre apart never differ by more than a few millimetres
    for (float x = -0.9f; x < 0.9f; x += 0.01f) {
        const glm::vec3 a = displace(m, { x, 0.6f, -2.2f }), b = displace(m, { x + 0.01f, 0.6f, -2.2f });
        CHECK(glm::distance(a, b) < 0.012f);
    }
}

TEST_CASE("a hard blow folds the panel; a knock leaves a smooth dimple; the folds are the seed's", "[deform]") {
    Impact m; m.p = { 0.0f, 0.95f, -1.5f }; m.dir = { 0.0f, -1.0f, 0.0f }; m.radius = 0.7f;
    auto roughness = [&](float depth, uint8_t seed) {
        m.depth = depth; m.seed = seed;
        // how far the skin is from the smooth dent, along a line over the bonnet
        float r = 0.0f;
        for (float x = -0.6f; x <= 0.6f; x += 0.02f) {
            const glm::vec3 p(x, 0.95f, -1.5f);
            const float smooth = depth * falloff(0.75f * std::abs(x), m.radius);
            r = std::max(r, std::abs(glm::dot(displace(m, p), m.dir) - smooth));
        }
        return r;
    };
    CHECK(roughness(0.02f, 3) < 1e-4f);                    // 2 cm: a dimple
    const float rough = roughness(0.25f, 3);
    CHECK(rough > 0.012f);                                  // 25 cm: folds of centimetres
    CHECK(rough < 0.25f * kFoldShare * 3.0f);
    // another seed, other folds
    m.depth = 0.25f;
    float diff = 0.0f;
    for (float x = -0.6f; x <= 0.6f; x += 0.05f) {
        m.seed = 3; const glm::vec3 a = displace(m, { x, 0.95f, -1.5f });
        m.seed = 4; const glm::vec3 b = displace(m, { x, 0.95f, -1.5f });
        diff = std::max(diff, glm::distance(a, b));
    }
    CHECK(diff > 0.005f);
    for (int k = 0; k < 200; ++k) { const float n = fold_noise(glm::vec3(0.037f * float(k), 0.011f * float(k), -0.023f * float(k)), 9); CHECK(n >= -1.0f); CHECK(n <= 1.0f); }
}

TEST_CASE("the cabin keeps its shape: the crumple zones give, the cell does not", "[deform]") {
    const Cell c = cell();
    REQUIRE(c.valid);
    CHECK(c.lo.z == Catch::Approx(kHip.z - 0.95f));
    CHECK(c.hi.z == Catch::Approx(kHip.z + 1.45f));          // (the body runs on behind: a rear bench)
    CHECK(cell_from(kHip, 0.9f, 1.45f, 1.2f).hi.z == Catch::Approx(kHip.z + 0.55f));      // (a two-seater)
    CHECK(limit(c, { 0.0f, 0.6f, -2.0f }) == Catch::Approx(kMaxCrush));
    CHECK(limit(c, { 0.9f, 0.6f, 0.0f }) == Catch::Approx(kCabinGive));
    CHECK(limit(c, { 0.0f, 0.6f, 2.1f }) == Catch::Approx(kMaxCrush));
    // no step in the limit along the car
    float prev = limit(c, { 0.0f, 0.6f, -2.2f });
    for (float z = -2.2f; z <= 2.2f; z += 0.01f) { const float l = limit(c, { 0.0f, 0.6f, z }); CHECK(std::abs(l - prev) < 0.06f); prev = l; }      // (round 6: 0.03 with kMaxCrush 0.55 - the blend is as wide, the step it spans larger)
    // held: never past the limit, the direction kept, small movements untouched
    const glm::vec3 big(0.3f, 0.0f, 0.9f);      // (along the car: the footwell, the dash - kCabinGive)
    const glm::vec3 h = hold(c, { -0.9f, 0.7f, 0.0f }, big);
    CHECK(glm::length(h) <= kCabinGive + 1e-5f);
    // across the car (a door in a side blow, 2026-12-12 round 2): kCabinSide, no more
    CHECK(glm::length(hold(c, { -0.9f, 0.7f, 0.0f }, glm::vec3(0.9f, 0.0f, 0.2f))) <= kCabinSide + 1e-5f);
    CHECK(glm::length(hold(c, { -0.9f, 0.7f, 0.0f }, glm::vec3(0.9f, 0.0f, 0.2f))) > kCabinGive + 0.05f);
    // no step in the limit as the way turns from along to across
    { float prev = limit(c, { -0.9f, 0.7f, 0.0f }, glm::vec3(0.0f, 0.0f, 1.0f));
      for (float a = 0.0f; a <= 1.5708f; a += 0.01f) { const float l = limit(c, { -0.9f, 0.7f, 0.0f }, glm::vec3(std::sin(a), 0.0f, std::cos(a))); CHECK(std::abs(l - prev) < 0.01f); prev = l; } }
    CHECK(glm::length(glm::cross(glm::normalize(h), glm::normalize(big))) < 1e-4f);
    CHECK(glm::distance(hold(c, { -0.9f, 0.7f, 0.0f }, glm::vec3(0.03f, 0.0f, 0.0f)), glm::vec3(0.03f, 0.0f, 0.0f)) < 1e-6f);
    CHECK(glm::length(hold(c, { 0.0f, 0.6f, -2.2f }, glm::vec3(0.0f, 0.0f, 3.0f))) <= kMaxCrush + 1e-5f);
}

TEST_CASE("a frontal crash at 60 km/h crumples the nose and leaves the cabin and the tail", "[deform]") {
    car_damage::State s = state();
    car_damage::hit(s, pieces(), glm::vec3(0.0f, 0.6f, -2.2f), glm::vec3(0.0f, 0.0f, 1.0f), 60.0f / 3.6f, 0.0f);
    REQUIRE(!s.marks.empty());
    CHECK(s.marks[0].dent == Catch::Approx(car_damage::kDentShare * crush_depth(60.0f / 3.6f, 1.0f)).margin(0.005f));
    const auto p0 = skin();
    const auto p1 = bent(s);
    float nose = 0.0f, cabin = 0.0f, tail = 0.0f;
    for (size_t i = 0; i < p0.size(); ++i) {
        const float d = glm::distance(p0[i], p1[i]);
        if (p0[i].z < -1.7f) nose = std::max(nose, d);
        else if (p0[i].z > s.cell.lo.z && p0[i].z < s.cell.hi.z) cabin = std::max(cabin, d);
        else if (p0[i].z > 1.6f) tail = std::max(tail, d);
    }
    CHECK(nose > 0.12f);
    CHECK(nose <= kMaxCrush + 1e-4f);
    CHECK(cabin <= kCabinGive + 1e-4f);
    CHECK(tail == 0.0f);
    // the cage's points round the cabin did not come in level by more than kCabinCage
    for (size_t i = 0; i < s.cage.pos.size(); ++i) {
        if (s.cage.rest[i].z < s.cell.lo.z || s.cage.rest[i].z > s.cell.hi.z) continue;
        const glm::vec3 d = s.cage.pos[i] - s.cage.rest[i];
        CHECK(std::sqrt(d.x * d.x + d.z * d.z) <= car_damage::kCabinCage + 1e-4f);
    }
}

TEST_CASE("a T-bone at 60 km/h dents the door a hand deep, not into the seat", "[deform]") {
    car_damage::State s = state();
    car_damage::hit(s, pieces(), glm::vec3(-0.9f, 0.7f, 0.0f), glm::vec3(1.0f, 0.0f, 0.0f), 60.0f / 3.6f, 0.0f);
    const auto p0 = skin();
    const auto p1 = bent(s);
    float door = 0.0f;
    for (size_t i = 0; i < p0.size(); ++i)
        if (std::abs(p0[i].z) < 0.6f && p0[i].x < -0.85f) door = std::max(door, glm::distance(p0[i], p1[i]));
    CHECK(door > 0.05f);
    CHECK(door <= kCabinSide + 1e-4f);                      // (2026-12-12 round 2: a door may come in kCabinSide across - not kCabinGive)
    for (size_t i = 0; i < s.cage.pos.size(); ++i) {
        if (s.cage.rest[i].z < s.cell.lo.z || s.cage.rest[i].z > s.cell.hi.z) continue;
        CHECK(std::abs(s.cage.pos[i].x - s.cage.rest[i].x) <= car_damage::kCabinCage + 1e-4f);
    }
}

TEST_CASE("a side blow: the door comes in further the harder it is, past the old 10 cm at 90 km/h, never past kCabinSide", "[deform]") {
    auto door_in = [](float kmh) {
        car_damage::State s = state();
        car_damage::hit(s, pieces(), glm::vec3(-0.9f, 0.7f, 0.0f), glm::vec3(1.0f, 0.0f, 0.0f), kmh / 3.6f, 0.0f);
        const auto p0 = skin();
        const auto p1 = bent(s);
        float most = 0.0f;
        for (size_t i = 0; i < p0.size(); ++i)
            if (std::abs(p0[i].z) < 0.6f && p0[i].x < -0.85f) most = std::max(most, p1[i].x - p0[i].x);      // (inward: +x)
        return most;
    };
    const float d30 = door_in(30.0f), d60 = door_in(60.0f), d90 = door_in(90.0f);
    WARN("side blow, the door's mark alone in: 30 km/h " << d30 << " m, 60 km/h " << d60 << " m, 90 km/h " << d90 << " m");
    CHECK(d30 < d60);
    CHECK(d60 <= d90 + 1e-4f);
    // (round 3: the people's room is the next test's - here the sill below it comes in too)
    CHECK(d90 > kCabinGive + 0.03f);
    CHECK(d90 <= kCabinSide + 1e-4f);
    CHECK(d30 < kCabinGive);
}

TEST_CASE("the people's room: three hard side blows never bring the skin in to where the occupants sit", "[deform]") {
    car_damage::State s = state();
    for (int k = 0; k < 3; ++k) car_damage::hit(s, pieces(), glm::vec3(-0.9f, 0.6f + 0.25f * float(k), 0.1f * float(k)), glm::vec3(1.0f, 0.0f, 0.0f), 25.0f, 0.0f);
    const Cell c = s.cell;
    REQUIRE(c.occ_x > 0.5f);
    const auto p0 = skin();
    const auto p1 = bent(s);
    int inside = 0; float deepest = 0.0f;
    for (size_t i = 0; i < p0.size(); ++i) {
        if (std::abs(p0[i].x) < c.occ_x + kOccMargin || p0[i].y < c.occ_y0 || p0[i].y > c.occ_y1 || p0[i].z < c.lo.z || p0[i].z > c.hi.z) continue;
        deepest = std::max(deepest, std::abs(p0[i].x) - std::abs(p1[i].x));
        if (std::abs(p1[i].x) < c.occ_x + kOccMargin - 1e-4f) ++inside;
    }
    CHECK(inside == 0);
    CHECK(deepest > 0.1f);                                    // (the door did come in)
    // smooth at the cell's ends: neighbours 1 cm apart along the car differ by millimetres
    for (float z = c.lo.z - 0.4f; z < c.lo.z + 0.4f; z += 0.01f) {
        const glm::vec3 a = keep_out(c, { -0.9f, 0.7f, z }, { -0.5f, 0.7f, z }), b = keep_out(c, { -0.9f, 0.7f, z + 0.01f }, { -0.5f, 0.7f, z + 0.01f });
        CHECK(std::abs(a.x - b.x) < 0.02f);
    }
}

TEST_CASE("blows that land on one place add up to the limit and no further", "[deform]") {
    car_damage::State s = state();
    for (int k = 0; k < 12; ++k) car_damage::hit(s, pieces(), glm::vec3(0.3f, 0.6f, -2.2f), glm::vec3(0.0f, 0.0f, 1.0f), 22.0f, 0.0f);
    CHECK(s.marks.size() <= 3);                             // (merged, not twelve)
    for (const auto& m : s.marks) CHECK(m.dent <= car_damage::kMaxDent + 1e-5f);
    const auto p0 = skin();
    const auto p1 = bent(s);
    for (size_t i = 0; i < p0.size(); ++i) CHECK(glm::distance(p0[i], p1[i]) <= kMaxCrush + 1e-4f);
}

// THE BUCKLE (2026-12-12): a frontal crush bows the panels that run along the blow - the bonnet tents, the wings
// bulge - in waves; on the blow's axis nothing goes sideways; the field stays smooth (no tear) and does not fold
// over itself (a point further in never ends up in front of one nearer the blow).
TEST_CASE("a frontal crush bows the bonnet and the wings out of line, smoothly, without folding over", "[deform]") {
    Impact m; m.p = { 0.0f, 0.55f, -2.2f }; m.dir = { 0.0f, 0.0f, 1.0f }; m.seed = 11;
    m.depth = wall_dent(25.0f); m.radius = crush_radius(25.0f);       // 90 km/h into a wall
    float up = 0.0f, down = 0.0f, out_r = 0.0f;
    for (float z = -2.2f; z <= -0.8f; z += 0.02f) {
        const glm::vec3 b = displace(m, { 0.2f, 0.95f, z });          // over the bonnet, a little off the middle
        up = std::max(up, b.y); down = std::min(down, b.y);
        out_r = std::max(out_r, displace(m, { 0.9f, 0.70f, z }).x);   // the right wing
    }
    CHECK(up > 0.25f * kBuckleShare * m.depth);                       // (it tents: a few cm at 90 km/h)
    CHECK(up < 1.2f * kBuckleShare * m.depth + kFoldShare * m.depth); // (and no more than the share and a fold)
    CHECK(down > -0.5f * up);                                         // (mostly outward)
    CHECK(out_r > 0.2f * kBuckleShare * m.depth);                     // the wing bulges out
    // on the axis: along the blow only
    const glm::vec3 ax = displace(m, m.p + glm::vec3(0.0f, 0.0f, 0.3f));
    CHECK(std::abs(ax.x) + std::abs(ax.y) < 0.03f);
    // smooth: neighbours a centimetre apart over the bonnet differ by millimetres
    for (float z = -2.2f; z <= -1.0f; z += 0.01f) {
        const glm::vec3 a = displace(m, { 0.2f, 0.95f, z }), b = displace(m, { 0.2f, 0.95f, z + 0.01f });
        CHECK(glm::distance(a, b) < 0.015f);
    }
    for (float x = -0.9f; x <= 0.9f; x += 0.01f) {
        const glm::vec3 a = displace(m, { x, 0.95f, -1.7f }), b = displace(m, { x + 0.01f, 0.95f, -1.7f });
        CHECK(glm::distance(a, b) < 0.015f);
    }
    // no folding over: along the blow, a point further in stays further in (the crush piles up, it does not pass through)
    for (float y : { 0.3f, 0.55f, 0.95f }) {
        float last = -1e9f;
        for (float z = -2.2f; z <= -0.6f; z += 0.01f) {
            const float now = z + displace(m, { 0.1f, y, z }).z;
            CHECK(now > last);
            last = now;
        }
    }
    // a knock (2 cm) does not buckle
    m.depth = 0.02f;
    for (float z = -2.2f; z <= -1.2f; z += 0.05f) CHECK(std::abs(displace(m, { 0.2f, 0.95f, z }).y) < 1e-5f);
}

// THE PARTS BEHIND A PIECE ARE BENT WITH THE BODY (2026-12-12, the owner: "no weird hidden panels underneath"). The crash
// beam behind the front bumper (car_inner_parts.h) stood as built while the nose round it was crushed: once the bumper
// was off it hung in the air ahead of the crushed face. Bent by the same damage as the skin it stays behind that face.
TEST_CASE("the parts behind a piece follow a crushed body: none ahead of the crushed face", "[deform]") {
    car_damage::State s = state();
    car_damage::hit(s, pieces(), glm::vec3(0.0f, 0.4f, -2.2f), glm::vec3(0.0f, 0.0f, 1.0f), 25.0f, 0.0f);      // 90 km/h into a wall
    car_inner::In in;
    in.piece = car_damage::kBumperF; in.lo = { -0.9f, 0.2f, -2.2f }; in.hi = { 0.9f, 0.55f, -2.0f };
    const car_damage::Pieces pc = pieces();
    for (int w = 0; w < 4; ++w) in.wheel[w] = pc.wheel[w];
    in.wheel_r = pc.wheel_r;
    const car_inner::Mesh m = car_inner::build(in);
    REQUIRE(!m.empty());
    // the nose's face as crushed: the skin's points of the face (z -2.2) where they went
    const auto p0 = skin();
    const auto p1 = bent(s);
    auto face_z = [&](glm::vec3 q) {      // (the crushed face's z at the face point nearest across)
        float best = 1e9f, z = 0.0f;
        for (size_t i = 0; i < p0.size(); ++i) {
            if (p0[i].z > -2.15f) continue;
            const float d = std::hypot(p0[i].x - q.x, p0[i].y - q.y);
            if (d < best) { best = d; z = p1[i].z; }
        }
        return z;
    };
    int ahead_rigid = 0, ahead_bent = 0; float out_rigid = 0.0f;
    const std::vector<car_damage::Frame> none;
    for (const glm::vec3& q : m.p) {
        glm::vec3 op, on; float sc;
        car_damage::deform(s, none, none, car_damage::Bind{}, q, glm::vec3(0.0f, 0.0f, -1.0f), op, on, sc);
        const float f = face_z(q);
        if (q.z < f - 0.02f) ++ahead_rigid;
        out_rigid = std::max(out_rigid, f - q.z);
        if (op.z < f - 0.02f) ++ahead_bent;
    }
    CHECK(ahead_rigid > 0);                          // (as built: the beam's ends out in front of the crushed nose ...
    CHECK(out_rigid > 0.05f);                        //  ... by centimetres - the marks alone here; in the game the cage's own crush adds to it)
    CHECK(ahead_bent == 0);                          // (bent with it: behind it)
}

TEST_CASE("a blow at a wheel knocks it out of line, and the car pulls; a touch does not", "[deform]") {
    const car_damage::Pieces pc = pieces();
    car_damage::State s = state();
    // the front left wheel struck from its side, ahead of the axle, at 50 km/h: its front goes in (to the right)
    car_damage::hit(s, pc, glm::vec3(-0.95f, 0.4f, -1.6f), glm::vec3(1.0f, 0.0f, 0.0f), 50.0f / 3.6f, 0.0f);
    CHECK(s.align[0].toe > 0.03f);
    CHECK(s.align[0].toe <= kMaxToe);
    CHECK(s.align[1].toe == 0.0f);                          // the far wheel: untouched
    CHECK(s.align[2].toe == 0.0f);
    CHECK(steer_pull(s.align[0], s.align[1], 0.55f) > 0.002f);       // it pulls to the right (a little: the rack is free - 2026-12-04 round 4)
    CHECK(steer_pull(s.align[0], s.align[1], 0.55f) <= 0.05f);
    CHECK(grip_left(s.align[0]) < 1.0f);
    CHECK(grip_left(s.align[0]) >= 0.7f);
    // mirrored: the right wheel struck from the right goes the other way by as much
    car_damage::State r = state();
    car_damage::hit(r, pc, glm::vec3(0.95f, 0.4f, -1.6f), glm::vec3(-1.0f, 0.0f, 0.0f), 50.0f / 3.6f, 0.0f);
    CHECK(r.align[1].toe == Catch::Approx(-s.align[0].toe));
    CHECK(r.align[1].camber == Catch::Approx(-s.align[0].camber));
    // a touch at 15 km/h: nothing
    car_damage::State t = state();
    car_damage::hit(t, pc, glm::vec3(-0.95f, 0.4f, -1.6f), glm::vec3(1.0f, 0.0f, 0.0f), 15.0f / 3.6f, 0.0f);
    CHECK(t.align[0].toe == 0.0f);
    // many blows: never past the most
    for (int k = 0; k < 30; ++k) car_damage::hit(s, pc, glm::vec3(-0.95f, 0.5f, -1.6f), glm::vec3(1.0f, 0.0f, 0.0f), 25.0f, 0.0f);
    CHECK(std::abs(s.align[0].toe) <= kMaxToe + 1e-6f);
    CHECK(std::abs(s.align[0].camber) <= kMaxCamber + 1e-6f);
}

TEST_CASE("a hard landing splays the wheels that took it; a soft one does not", "[deform]") {
    car_damage::State s = state();
    CHECK(!car_damage::landing(s, 4.0f, 0xFu));
    CHECK(s.align[0].camber == 0.0f);
    const uint16_t gen = s.gen;
    CHECK(car_damage::landing(s, 14.0f, 0x3u));             // the front pair
    CHECK(s.gen != gen);
    CHECK(s.align[0].camber > 0.02f);                       // the left wheel's top leans in (to the right)
    CHECK(s.align[1].camber < -0.02f);
    CHECK(s.align[2].camber == 0.0f);                       // the rear pair was in the air
    for (int k = 0; k < 40; ++k) car_damage::landing(s, 30.0f, 0xFu);
    for (const Align& a : s.align) { CHECK(std::abs(a.camber) <= kMaxCamber + 1e-6f); CHECK(std::abs(a.toe) <= kMaxToe + 1e-6f); }
}

TEST_CASE("the wire carries the crumple: deep dents, seeds, the wheels - in a few hundred bytes", "[deform]") {
    const car_damage::Pieces pc = pieces();
    car_damage::State s = state();
    car_damage::hit(s, pc, glm::vec3(0.0f, 0.6f, -2.2f), glm::vec3(0.0f, 0.0f, 1.0f), 100.0f / 3.6f, 0.0f);
    car_damage::hit(s, pc, glm::vec3(-0.95f, 0.4f, -1.6f), glm::vec3(1.0f, 0.0f, 0.0f), 50.0f / 3.6f, 3.0f);
    car_damage::landing(s, 12.0f, 0xCu);
    const std::vector<uint8_t> w = car_damage::encode(s, 3);
    CHECK(w.size() <= 15 + 3 * s.cage.pos.size() + 11 * size_t(car_damage::kMaxMarks) + 16);
    CHECK(w.size() < 200);                                  // two blows and a landing
    car_damage::State r = state();
    uint8_t car = 0;
    REQUIRE(car_damage::decode(w.data(), w.size(), car, r));
    CHECK(car == 3);
    REQUIRE(r.marks.size() == s.marks.size());
    for (size_t i = 0; i < s.marks.size(); ++i) {
        CHECK(r.marks[i].dent == Catch::Approx(s.marks[i].dent).margin(0.0011f));
        CHECK(r.marks[i].seed == s.marks[i].seed);
        CHECK(r.marks[i].r == Catch::Approx(s.marks[i].r).margin(0.006f));
    }
    for (int k = 0; k < 4; ++k) {
        CHECK(r.align[k].toe == Catch::Approx(s.align[k].toe).margin(kMaxToe / 127.0f));
        CHECK(r.align[k].camber == Catch::Approx(s.align[k].camber).margin(kMaxCamber / 127.0f));
    }
    // the skin both machines draw is the same to a few millimetres
    const auto a = bent(s), b = bent(r);
    float worst = 0.0f;
    for (size_t i = 0; i < a.size(); ++i) worst = std::max(worst, glm::distance(a[i], b[i]));
    CHECK(worst < 0.03f);
}
