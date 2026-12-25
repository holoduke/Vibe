// The military cargo ship of Port Shoreside (engine/cargo_ship.h): her way in, her berth, the ramp, what one walks on.
#include <catch2/catch_test_macros.hpp>
#include "engine/cargo_ship.h"
#include "engine/harbor_ship.h"
#include "game/level.h"
#include <cstring>

namespace {
using namespace vibe;
using namespace vibe::cargo_ship;
constexpr float kSea = -4.18f;

const Body& body() {
    static const Body b = [] { Body q; REQUIRE(read(VIBE_SOURCE_DIR "/assets/boats/cargo_ship.col", q)); return q; }();
    return b;
}
struct Model { vec3 lo{ 1e9f }, hi{ -1e9f }; size_t tris = 0; std::vector<game::MeshGroup> groups; };
const Model& model() {
    static const Model m = [] {
        Model q; q.groups = game::load_mesh_groups(VIBE_SOURCE_DIR "/assets/boats/cargo_ship.mesh");
        for (const auto& g : q.groups) {
            q.tris += g.mesh.idx.size() / 3;
            const std::string set = g.name.substr(0, g.name.find('.'));
            if (set == "ramp" || set == "scan1" || set == "scan2") continue;      // (modelled round their pivots)
            for (const auto& v : g.mesh.verts) { q.lo = glm::min(q.lo, v.p); q.hi = glm::max(q.hi, v.p); }
        }
        return q;
    }();
    return m;
}
// The highest box top under a point of her frame, not over `from`.
float floor_at(float x, float z, float from) {
    float y = -1e9f;
    for (const Box& b : body().boxes) if (x >= b.lo.x && x <= b.hi.x && z >= b.lo.z && z <= b.hi.z && b.hi.y <= from) y = std::max(y, b.hi.y);
    return y;
}
// May a walker (0.6 m broad, 1.8 m tall) stand at `p` of her frame, his feet at p.y?
bool room_at(vec3 p) {
    for (const Box& b : body().boxes)
        if (p.x + .3f > b.lo.x && p.x - .3f < b.hi.x && p.z + .3f > b.lo.z && p.z - .3f < b.hi.z && p.y + 1.8f > b.lo.y && p.y + .46f < b.hi.y) return false;
    return true;
}
}

TEST_CASE("The cargo ship's model is as long, broad and deep as the rules say", "[cargo_ship]") {
    const Model& m = model();
    REQUIRE(m.tris > 200000);
    CHECK(m.hi.x < kHalfLength + 0.6f); CHECK(m.lo.x > -kHalfLength - 2.2f);       // (the ensign flies over the stern)
    CHECK(m.hi.z < kHalfBeam + 0.62f); CHECK(m.lo.z > -kHalfBeam - 0.62f);         // (the wings' sidelights)
    CHECK(m.lo.y > -kDraught - 0.2f);
}

TEST_CASE("The cargo ship sails through the breakwater's opening and keeps clear of Marea on her whole way", "[cargo_ship][harbor]") {
    // tools/harbor/make_harbor.py: the moles end at y 30 and -10 (x 192.4 .. 201.6 with their boulders), the beacons stand behind the ends.
    const harbor::Ship marea;
    float nearest = 1e9f;
    for (float s = 0.0f; s < kPeriod; s += 0.25f) {
        const Pose p = pose(s, kSea);
        const float bow = p.at.x - kHalfLength, stern = p.at.x + kHalfLength + 2.0f;
        const float north = p.at.z - kHalfBeam - 0.6f, south = p.at.z + kHalfBeam + 0.6f;
        if (bow < 203.0f && stern > 191.0f) { CHECK(north + 30.0f > 5.0f); CHECK(10.0f - south > 5.0f); }
        CHECK(bow > 63.4f);
        for (const auto& b : marea.boxes) {
            const vec3 lo = harbor::Ship::origin + b.center - b.half_extents, hi = harbor::Ship::origin + b.center + b.half_extents;
            const float dx = std::max(std::max(bow - hi.x, lo.x - stern), 0.0f), dz = std::max(std::max(north - hi.z, lo.z - south), 0.0f);
            nearest = std::min(nearest, std::sqrt(dx * dx + dz * dz));
        }
        CHECK(std::abs(p.roll) < 0.0152f); CHECK(std::abs(p.at.y - kSea) < 0.16f);
    }
    CHECK(nearest > 4.5f);
    // no jump where the clock begins again
    const Pose a = pose(kPeriod - 0.01f, kSea), b = pose(0.0f, kSea);
    CHECK(glm::distance(a.at, b.at) < 0.02f); CHECK(std::abs(a.roll - b.roll) < 0.001f);
}

TEST_CASE("The ramp lies on the jetty at every tide while she is at rest and is shut before she moves", "[cargo_ship]") {
    for (float s = 0.0f; s < kPeriod; s += 0.5f) if (pose(s, kSea).at.x > kBerth.x + 0.05f) CHECK(ramp_down(s) == 0.0f);
    CHECK(ramp_down(150.0f) == 1.0f);
    for (float tide : { -0.3f, 0.0f, 0.3f }) {
        const float a = ramp_angle(1.0f, kSea + tide + kHinge.y - kJettyTop);
        CHECK(std::abs(a) < glm::radians(12.0f));
        const float tip_y = kSea + tide + kHinge.y + std::sin(a) * kRampLength, tip_z = kBerth.z - (kHinge.z - std::cos(a) * kRampLength);
        CHECK(std::abs(tip_y - kJettyTop) < 0.10f);
        CHECK(tip_z > kJettyEdge + 0.2f); CHECK(tip_z < kJettyEdge + 1.2f);
        std::vector<Box> r; ramp_boxes(a, r);
        CHECK(std::abs(r.front().hi.y - 2.6f) < 0.30f);
        for (size_t i = 1; i < r.size(); ++i) CHECK(std::abs(r[i].hi.y - r[i - 1].hi.y) < 0.2f);
    }
    CHECK(ramp_angle(0.0f, 0.0f) > 1.57f);
}

TEST_CASE("Her decks are where the mesh has them", "[cargo_ship]") {
    struct { float x, z, y, from; } const at[] = {
        { 9, -6.2f, 2.6f, 5 }, { -9, 1.5f, 2.6f, 5 }, { 24, 7.0f, 7.0f, 9 }, { -41, 3, 7.0f, 9 }, { -45, 5.4f, 7.0f, 9 }, { 40, 3.2f, 9.4f, 11 },
        { -20, 0, 7.0f, 9 }, { -33, 7.0f, 9.8f, 12 }, { -21, 0, 12.6f, 14 }, { -20, 7.4f, 12.6f, 14 } };
    for (const auto& q : at) {
        CAPTURE(q.x, q.z, q.y);
        CHECK(std::abs(floor_at(q.x, q.z, q.from) - q.y) < 0.03f);
        // a triangle of the model lies there too
        bool found = false;
        for (const auto& g : model().groups) {
            const auto& m = g.mesh;
            for (size_t i = 0; i + 2 < m.idx.size() && !found; i += 3) {
                const vec3 a = m.verts[m.idx[i]].p, b = m.verts[m.idx[i + 1]].p, c = m.verts[m.idx[i + 2]].p;
                if (std::abs(a.y - q.y) > 0.03f || std::abs(b.y - q.y) > 0.03f || std::abs(c.y - q.y) > 0.03f) continue;
                const auto side = [&](vec3 u, vec3 v) { return (v.x - u.x) * (q.z - u.z) - (v.z - u.z) * (q.x - u.x); };
                const float d0 = side(a, b), d1 = side(b, c), d2 = side(c, a);
                found = (d0 >= 0 && d1 >= 0 && d2 >= 0) || (d0 <= 0 && d1 <= 0 && d2 <= 0);
            }
            if (found) break;
        }
        CHECK(found);
    }
}

TEST_CASE("One can walk from the ramp through the hold, up the stairs, to the bridge", "[cargo_ship]") {
    // The way as points of her frame (x, z), walked in steps of 5 cm; a step up is at most what the walker's legs take (0.45 m).
    const vec3 way[] = { { 10, 0, -6.6f }, { 8.2f, 0, -3.0f }, { 8.2f, 0, 3.55f }, { -22.15f, 0, 3.55f }, { -22.15f, 0, 5.65f }, { -29.8f, 0, 5.65f },
                         { -30.65f, 0, 3.2f }, { -30.65f, 0, 0.0f }, { -19.55f, 0, 0.0f }, { -30.65f, 0, 0.0f }, { -30.65f, 0, 4.05f }, { -23.8f, 0, 4.05f }, { -23.8f, 0, 2.4f }, { -30.65f, 0, 2.4f }, { -30.65f, 0, 4.05f }, { -23.6f, 0, 4.05f }, { -21.5f, 0, 0.0f } };
    float y = 2.6f;
    for (size_t i = 0; i + 1 < std::size(way); ++i) {
        const vec3 a = way[i], b = way[i + 1];
        const int n = std::max(1, int(glm::distance(a, b) / 0.05f));
        for (int k = 0; k <= n; ++k) {
            const vec3 p = glm::mix(a, b, float(k) / float(n));
            // the feet stand on the highest thing under their square
            float f = -1e9f;
            for (float dx : { -.28f, 0.f, .28f }) for (float dz : { -.28f, 0.f, .28f }) f = std::max(f, floor_at(p.x + dx, p.z + dz, y + 0.45f));
            CAPTURE(i, p.x, p.z, y, f);
            REQUIRE(f > y - 0.5f);
            y = f;
            REQUIRE(room_at({ p.x, y, p.z }));
        }
    }
    CHECK(std::abs(y - 12.6f) < 0.05f);
}

TEST_CASE("Who stands still on her deck keeps his place on it, at rest and under way", "[cargo_ship]") {
    const vec3 place(2200.0f, 24.08f, 4470.0f);
    const mat4 still = matrix(pose(150.0f, kSea), place);
    CHECK(deck_move(still, still, vec3(still[3]) + vec3(30, 3, 5)) == vec3(0.0f));
    // two minutes out and to the turn, in the game's steps
    vec3 feet = vec3(matrix(pose(150.0f, kSea), place) * glm::vec4(-30.0f, 7.0f, 3.0f, 1.0f));
    mat4 prev = still;
    for (int i = 1; i <= 120 * 120; ++i) {
        const mat4 now = matrix(pose(150.0f + float(i) / 120.0f, kSea), place);
        feet += deck_move(prev, now, feet); prev = now;
    }
    const vec3 l(glm::inverse(glm::mat3(prev)) * (feet - vec3(prev[3])));
    CHECK(glm::distance(l, vec3(-30.0f, 7.0f, 3.0f)) < 0.08f);
}

TEST_CASE("cargo ship: her model comes and goes with the eye, the fine things close by only", "[cargo_ship]") {
    size_t tris[2] = { 0, 0 };
    for (const auto& g : model().groups) {
        const float show = show_of(g.name);
        const int b = bank_of(show);
        tris[b] += g.mesh.idx.size() / 3;
        // whatever a bank holds is there before it is drawn: its reach is past the furthest place its things show from
        if (show > 0.0f && b == 1) CHECK(show + kHalfLength + 100.0f < kBank[1].in);
    }
    CHECK(tris[0] > 0); CHECK(tris[1] > tris[0] / 4);      // (worth a bank of its own)
    CHECK(show_of("d95_mess.lino") == 95.0f); CHECK(show_of("deck~2.nonskid") == 0.0f); CHECK(show_of("d420_rail.iron") == 420.0f);
    CHECK(bank_of(95.0f) == 1); CHECK(bank_of(0.0f) == 0); CHECK(bank_of(420.0f) == 0);
    for (int b : { 0, 1 }) {      // (at the edge it does not come and go: kept a good way past where it came)
        CHECK(bank_wanted(b, false, kBank[b].in - 1.0f)); CHECK_FALSE(bank_wanted(b, false, kBank[b].in + 1.0f));
        CHECK(bank_wanted(b, true, kBank[b].in + 100.0f)); CHECK_FALSE(bank_wanted(b, true, kBank[b].out + 1.0f));
    }
}
