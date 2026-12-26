// The military cargo ship of Port Shoreside (engine/cargo_ship.h): her way in, her berth, the ramp, what one walks on.
#include <catch2/catch_test_macros.hpp>
#include "engine/cargo_ship.h"
#include "engine/cargo_ship_wake.h"
#include "engine/sailing.h"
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

TEST_CASE("The cargo ship keeps clear of the port, the moored ship and the yachts all the way round, and sails ahead", "[cargo_ship][harbor]") {
    // tools/harbor/make_harbor.py, harbor_kit.py: the moles with their boulders, the jetty with its head and fenders, the pontoon, Marea.
    struct R { float x0, x1, z0, z1; };
    std::vector<R> about{ { 40, 200, -110, -92.5f }, { 40, 200, 72.5f, 110 }, { 192.4f, 201.6f, -110, -30 }, { 192.4f, 201.6f, 10, 110 }, { 40, 112, -0.17f, 6.4f }, { 40, 87, 16.4f, 19.6f } };
    const harbor::Ship marea;
    for (const auto& b : marea.boxes) { const vec3 c = harbor::Ship::origin + b.center; about.push_back({ c.x - b.half_extents.x, c.x + b.half_extents.x, c.z - b.half_extents.z, c.z + b.half_extents.z }); }
    const glm::vec2 hull[] = { { -49.5f, -8.8f }, { -49.5f, 0 }, { -49.5f, 8.8f }, { -30, 8.8f }, { -10, 8.8f }, { 14, 8.8f }, { 30, 6.5f }, { 40, 3.5f }, { 48.6f, 0 }, { 40, -3.5f }, { 30, -6.5f }, { 14, -8.8f }, { -10, -8.8f }, { -30, -8.8f } };
    float nearest = 1e9f, when = 0.0f, by = 0.0f, astern = 0.0f, fastest = 0.0f, spin = 0.0f, push = 0.0f;
    for (float s = 0.0f; s < kPeriod; s += 0.25f) {
        const Pose p = pose(s, kSea);
        const float c = std::cos(p.heading), n = std::sin(p.heading);
        const bool rest = s >= kRest0 - 52.0f && s <= kRest1 + 16.0f;      // (alongside: she lies against the jetty's fenders)
        for (size_t i = 0; i < std::size(hull); ++i) for (int k = 0; k < 8; ++k) {
            const glm::vec2 h = glm::mix(hull[i], hull[(i + 1) % std::size(hull)], float(k) / 8.0f), q(p.at.x + c * h.x - n * h.y, p.at.z + n * h.x + c * h.y);
            for (const R& r : about) {
                const float dx = std::max(std::max(r.x0 - q.x, q.x - r.x1), 0.0f), dz = std::max(std::max(r.z0 - q.y, q.y - r.z1), 0.0f), d = std::sqrt(dx * dx + dz * dz);
                if (rest && r.z0 == -0.17f) CHECK(d > 0.8f); else if (d < nearest) { nearest = d; when = s; by = r.x0; }
            }
        }
        const Pose q = pose(s + 0.25f, kSea);
        if (p.speed < 0.0f) astern -= 0.25f * p.speed;
        fastest = std::max(fastest, p.speed); spin = std::max(spin, std::abs(p.turn));
        push = std::max(push, glm::distance(p.vel, q.vel) / 0.25f);
        CHECK(glm::distance(p.at, q.at) < 0.25f * 9.0f); CHECK(std::abs(std::remainder(p.heading - q.heading, 6.2831853f)) < 0.25f * 0.05f);
        CHECK(std::abs(p.roll) < 0.075f); CHECK(std::abs(p.pitch) < 0.016f); CHECK(std::abs(p.at.y - kSea) < 0.36f);
    }
    CAPTURE(nearest, when, by, astern, fastest, spin, push);
    CHECK(nearest > 2.5f);
    CHECK(astern < 45.0f);                              // (only what it takes to clear the jetty)
    CHECK(fastest > 6.0f); CHECK(fastest < 8.5f);
    CHECK(spin < 0.045f); CHECK(push < 0.30f);
    // at rest: still, straight with the axes
    for (float s : { kRest0 + 0.5f, 150.0f, kRest1 - 0.5f }) { const Pose p = pose(s, kSea); CHECK(glm::distance(glm::vec2(p.at.x, p.at.z), glm::vec2(kBerth.x, kBerth.z)) < 0.002f); CHECK_FALSE(Turned(matrix(p, vec3(0))).any()); }
    // no jump where the clock begins again
    const Pose a = pose(kPeriod - 0.01f, kSea), b = pose(0.0f, kSea);
    CHECK(glm::distance(a.at, b.at) < 0.1f); CHECK(std::abs(a.roll - b.roll) < 0.001f);
    CHECK(std::fmod(3600.0f, kPeriod) == 0.0f);         // (the harbour's hour)
    // the yachts, in every second of the hour
    float yacht = 1e9f;
    for (int s = 0; s < 3600; ++s) { const Pose p = pose(float(s), kSea); for (int i = 0; i < sailing::kSailing; ++i) yacht = std::min(yacht, glm::distance(sailing::place(i, float(s)).at, glm::vec2(2200.0f + p.at.x, 4470.0f + p.at.z))); }
    CAPTURE(yacht); CHECK(yacht > 90.0f);
    CHECK(pose(kHornIn, kSea).at.x > 260.0f); CHECK(pose(kHornIn, kSea).at.x < 500.0f);
}

TEST_CASE("Who walks on the cargo ship while she turns walks on her own deck", "[cargo_ship]") {
    const vec3 place(2200.0f, 24.08f, 4470.0f);
    const mat4 m = matrix(pose(kRest1 + 80.0f, kSea), place);
    const Turned T(m);
    REQUIRE(T.any());
    const vec3 l(-30.0f, 7.0f, 3.0f), w(m * glm::vec4(l, 1.0f)), q = T.point(w);
    // where world_box puts a box of hers round that place, he stands
    const auto b = world_box(m, { l - vec3(0.5f), l + vec3(0.5f) }, 0.0f);
    CHECK(std::abs(q.x - 0.5f * (b.min.x + b.max.x)) < 0.05f); CHECK(std::abs(q.z - 0.5f * (b.min.z + b.max.z)) < 0.05f);
    CHECK(glm::distance(T.point(q, -1.0f), w) < 1e-3f);
    // the same turn for a direction as for the angle one looks at (forward = (sin, -cos))
    const float yaw = 0.7f; const vec3 f = T.dir({ std::sin(yaw), 0, -std::cos(yaw) });
    CHECK(glm::distance(f, vec3(std::sin(yaw + T.by), 0, -std::cos(yaw + T.by))) < 1e-5f);
}

TEST_CASE("The cargo ship's wake lies behind her, spreads as a ship's does and is no taller than the sea's search allows", "[cargo_ship]") {
    const glm::vec2 place(2200.0f, 4470.0f);
    CHECK_FALSE(wake::make(150.0f, place).on());
    CHECK_FALSE(wake::make(kRest1 + 90.0f, place).on());         // (swinging: no way on her)
    const float s = 490.0f; const Pose p = pose(s, 0.0f); const wake::Wake w = wake::make(s, place);
    REQUIRE(w.on());
    const glm::vec2 at = place + glm::vec2(p.at.x, p.at.z), ahead(std::cos(p.heading), std::sin(p.heading)), side(-ahead.y, ahead.x);
    CHECK(wake::height(w, at + 70.0f * ahead) == 0.0f);          // nothing before her
    float hi = 0, lo = 0, far_out = 0;
    for (float t = 0.0f; t < kPeriod; t += 6.0f) {
        const wake::Wake q = wake::make(t, place); if (!q.on()) continue;
        const Pose r = pose(t, 0.0f); const glm::vec2 c = place + glm::vec2(r.at.x, r.at.z);
        for (float x = -500.0f; x < 500.0f; x += 7.0f) for (float z = -500.0f; z < 500.0f; z += 7.0f) { const float h = wake::height(q, c + glm::vec2(x, z)); REQUIRE(std::isfinite(h)); hi = std::max(hi, h); lo = std::min(lo, h); }
    }
    CAPTURE(hi, lo); CHECK(hi > 0.35f); CHECK(hi < wake::SH_UP); CHECK(lo > -wake::SH_DOWN);
    // well outside the arms the sea is untouched
    for (float a = 60.0f; a < 200.0f; a += 5.0f) for (float k : { -1.0f, 1.0f }) far_out = std::max(far_out, std::abs(wake::height(w, at - a * ahead + k * (0.36f * (a + 48.0f) + 60.0f) * side)));
    CHECK(far_out < 0.03f);
    // the box round it: nothing is cut off there
    for (float u = 0.0f; u <= 1.0f; u += 0.01f) { const glm::vec2 a(w.v[1].x, w.v[1].y), b(w.v[1].z, w.v[1].w);
        for (glm::vec2 e : { glm::vec2(glm::mix(a.x, b.x, u), a.y + 0.1f), glm::vec2(glm::mix(a.x, b.x, u), b.y - 0.1f), glm::vec2(a.x + 0.1f, glm::mix(a.y, b.y, u)), glm::vec2(b.x - 0.1f, glm::mix(a.y, b.y, u)) }) CHECK(std::abs(wake::height(w, e)) < 0.05f); }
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
    CHECK(glm::distance(l, vec3(-30.0f, 7.0f, 3.0f)) < 0.35f);      // (2 mm a second: the grain of a float two kilometres out, through a swing of 210 degrees)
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
