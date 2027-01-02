// Sway (engine/sway.h): the spring bones of loose cloth and long hair.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "engine/sway.h"

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>
#include <string>
#include <vector>

using namespace vibe;
using Catch::Matchers::WithinAbs;

namespace {
// One chain of three bones hanging 10 cm a bone from (0, 1, 0), riding on joint 0.
const char* kText =
    "sway 1\n"
    "chain 96 3 60 0.35 0.6 0.3 0.01 1\n"
    "p 0 1.0 0  0 1 0 0 0 0 0 0\n"
    "p 0 0.9 0  0 1 0 0 0 0 0 0\n"
    "p 0 0.8 0  0 1 0 0 0 0 0 0\n"
    "p 0 0.7 0  0 1 0 0 0 0 0 0\n";

std::vector<glm::vec4> identity_rows(int n) {
    std::vector<glm::vec4> r(size_t(n) * 3);
    for (int i = 0; i < n; ++i) { r[size_t(i) * 3] = { 1, 0, 0, 0 }; r[size_t(i) * 3 + 1] = { 0, 1, 0, 0 }; r[size_t(i) * 3 + 2] = { 0, 0, 1, 0 }; }
    return r;
}
void set_row(std::vector<glm::vec4>& rows, int row, const glm::mat3& R, glm::vec3 T) {
    rows[size_t(row) * 3 + 0] = glm::vec4(R[0][0], R[1][0], R[2][0], T.x);
    rows[size_t(row) * 3 + 1] = glm::vec4(R[0][1], R[1][1], R[2][1], T.y);
    rows[size_t(row) * 3 + 2] = glm::vec4(R[0][2], R[1][2], R[2][2], T.z);
}
// The body's joint 0 moved by `off` and turned by R about (0, 1, 0); the chain simulated for `secs` at `fps`.
struct Run {
    sway::Def d;
    sway::State s;
    std::vector<glm::vec4> rows = identity_rows(sway::kRows);
    std::vector<glm::vec3> t;
    std::vector<glm::mat3> tilt;
    sway::Env env;
    const people_caps::Capsule* caps = nullptr;
    Run() { REQUIRE(sway::parse(kText, 1.0f, d)); }
    void pose(glm::vec3 off, const glm::mat3& R = glm::mat3(1.0f)) {
        const glm::vec3 pivot(0.0f, 1.0f, 0.0f);
        set_row(rows, 0, R, pivot + off - R * pivot);
        sway::targets(d, rows, t);
        tilt.assign(t.size(), R);
    }
    void frame(float dt) { sway::step(d, s, t, tilt, caps, 1.0f, 1.0f, env, dt, true); env.time += dt; }
};
}  // namespace

TEST_CASE("sway: visible walking clothes keep moving across cheaper body poses", "[sway]") {
    CHECK(sway::simulate_visible(0, 9.f, true, false));
    CHECK(sway::simulate_visible(1, 15.f, true, false));
    CHECK(sway::simulate_visible(2, 24.f, true, false));
    CHECK_FALSE(sway::simulate_visible(2, 24.f, false, false));
    CHECK_FALSE(sway::simulate_visible(1, 27.f, true, false));
    CHECK_FALSE(sway::simulate_visible(3, 10.f, true, false));
    CHECK_FALSE(sway::simulate_visible(0, 8.f, true, true));
}

TEST_CASE("sway: the cook's text is read, a bad one refused", "[sway]") {
    sway::Def d;
    REQUIRE(sway::parse(kText, 2.0f, d));
    REQUIRE(d.c.size() == 1);
    REQUIRE(d.p.size() == 4);
    CHECK(d.c[0].row == 96);
    CHECK(d.c[0].bones == 3);
    CHECK_THAT(d.p[3].rest.y, WithinAbs(1.4, 1e-5));            // (the engine's scale)
    CHECK_THAT(d.c[0].radius, WithinAbs(0.02, 1e-6));
    CHECK(d.last_row() == 99);
    std::string why;
    CHECK_FALSE(sway::parse("sway 1\nchain 96 3 60 0.35 0.6 0.3 0.01 1\np 0 1 0  0 1 0 0 0 0 0 0\n", 1.0f, d, &why));      // too few joints
    CHECK_FALSE(sway::parse("sway 1\nchain 40 1 60 0.35 0.6 0.3 0.01 1\np 0 1 0  0 1 0 0 0 0 0 0\np 0 1 0  0 1 0 0 0 0 0 0\n", 1.0f, d, &why));   // a body row
    CHECK_FALSE(sway::parse("hello\n", 1.0f, d, &why));
}

TEST_CASE("sway: on the targets the rows are the body's own - drawn as before", "[sway]") {
    Run r;
    const glm::mat3 R = glm::mat3(glm::rotate(glm::mat4(1.0f), 0.6f, glm::vec3(0.3f, 0.2f, 0.9f)));
    r.pose({ 0.4f, 0.1f, -0.2f }, R);
    sway::write_rows(r.d, r.t, r.rows);
    for (int b = 0; b < 3; ++b)
        for (glm::vec3 p : { glm::vec3(0.02f, 0.93f, 0.01f), glm::vec3(-0.03f, 0.74f, 0.02f) }) {
            const glm::vec3 a = sway::row_point(&r.rows[size_t(96 + b) * 3], p), want = sway::row_point(&r.rows[0], p);
            CHECK(glm::distance(a, want) < 1e-4f);
        }
}

TEST_CASE("sway: hangs still on a still body; settles after a push", "[sway]") {
    Run r;
    r.pose({});
    r.frame(1.0f / 60.0f);
    for (int i = 0; i < 120; ++i) r.frame(1.0f / 60.0f);
    for (size_t i = 0; i < r.t.size(); ++i) CHECK(glm::distance(r.s.x[i], r.t[i]) < 1e-4f);      // (the rest pose is its own balance: no sag)
    r.s.v[3] = { 1.5f, 0.0f, 0.0f };
    float far_ = 0.0f;
    for (int i = 0; i < 30; ++i) { r.frame(1.0f / 60.0f); far_ = std::max(far_, glm::distance(r.s.x[3], r.t[3])); }
    CHECK(far_ > 0.02f);                                         // it swung
    for (int i = 0; i < 600; ++i) r.frame(1.0f / 60.0f);
    for (size_t i = 0; i < r.t.size(); ++i) { CHECK(glm::distance(r.s.x[i], r.t[i]) < 2e-3f); CHECK(glm::length(r.s.v[i]) < 5e-3f); }
}

TEST_CASE("sway: hair made slanting backward hangs down, and lies on the back when there is one", "[sway]") {
    // (two bones of 8 cm going 35 degrees back, as the cook's: on a garment's row it keeps the shape, on a hair's it hangs)
    const auto text = [](int row) {
        return "sway 1\nchain " + std::to_string(row) + " 2 28 0.26 0.8 0.2 0.015 1\np 0 1.60 0.10  0 1 0 0 0 0 0 0\np 0 1.5345 0.1459  0 1 0 0 0 0 0 0\np 0 1.4690 0.1918  0 1 0 0 0 0 0 0\n";
    };
    const auto back = [](const Run& r) { return r.s.x[2].z - r.s.x[0].z; };
    for (const int row : { 96, 128 }) {
        Run r;
        r.d = {};
        REQUIRE(sway::parse(text(row), 1.0f, r.d));
        r.pose({});
        for (int i = 0; i < 600; ++i) r.frame(1.0f / 60.0f);
        INFO("row " << row << ": " << back(r) * 100.0f << " cm back over 16 cm of hair (made 9.2)");
        if (row == 96) CHECK_THAT(back(r), WithinAbs(0.0918, 1e-3));
        else { CHECK(back(r) < 0.05f); CHECK(back(r) > 0.0f); }
        for (size_t i = 1; i < 3; ++i) CHECK_THAT(glm::distance(r.s.x[i], r.s.x[i - 1]), WithinAbs(0.08, 1e-3));
        for (const glm::vec3& v : r.s.v) CHECK(glm::length(v) < 5e-3f);
        if (row == 96) continue;
        // (a back 3 cm behind the root, its skin upright)
        std::array<people_caps::Capsule, people_caps::kCaps> caps{};
        caps[0].a = { 0.0f, 1.0f, 0.03f }; caps[0].b = { 0.0f, 1.55f, 0.03f }; caps[0].r = 0.10f;
        r.caps = caps.data();
        for (int i = 0; i < 600; ++i) r.frame(1.0f / 60.0f);
        CHECK(r.s.x[2].z > 0.03f + 0.10f + 0.015f - 2e-3f);      // (on the skin, not in it)
    }
}

TEST_CASE("sway: a tilted body - the chain hangs toward the ground, its bones keep their length", "[sway]") {
    Run r;
    r.pose({});
    r.frame(1.0f / 60.0f);
    const glm::mat3 R = glm::mat3(glm::rotate(glm::mat4(1.0f), glm::radians(70.0f), glm::vec3(0, 0, 1)));      // the rest chain now points sideways (+x)
    r.pose({}, R);
    for (int i = 0; i < 400; ++i) r.frame(1.0f / 60.0f);
    CHECK(r.t[3].x > 0.25f);
    CHECK(r.s.x[3].y < r.t[3].y - 0.03f);                        // lower than the rigid place
    for (int i = 1; i < 4; ++i) CHECK_THAT(glm::distance(r.s.x[size_t(i)], r.s.x[size_t(i) - 1]), WithinAbs(0.1, 1e-3));
    CHECK(glm::distance(r.s.x[0], r.t[0]) < 1e-5f);              // the root stays on the body
}

TEST_CASE("sway: lags a body that starts to move, never beyond its limit", "[sway]") {
    Run r;
    r.pose({});
    r.frame(1.0f / 60.0f);
    float lag = 0.0f, worst = 0.0f;
    for (int i = 1; i <= 90; ++i) {
        r.pose({ 3.0f * float(i) / 60.0f, 0.0f, 0.0f });       // 3 m/s from a standstill
        r.frame(1.0f / 60.0f);
        lag = std::max(lag, r.t[3].x - r.s.x[3].x);
        for (int k = 1; k < 4; ++k) worst = std::max(worst, glm::distance(r.s.x[size_t(k)], r.t[size_t(k)]) - 0.3f * float(k) / 3.0f);
    }
    CHECK(lag > 0.03f);
    CHECK(worst < 1e-4f);
}

TEST_CASE("sway: a capsule is not entered", "[sway]") {
    Run r;
    // a thigh-sized capsule that moves through where the chain hangs
    people_caps::Capsule caps[people_caps::kCaps] = {};
    r.caps = caps;
    r.pose({});
    r.frame(1.0f / 60.0f);
    float least = 1e9f;
    for (int i = 0; i < 240; ++i) {
        const float x = -0.4f + 0.8f * float(i) / 240.0f;
        caps[0] = { { x, 0.95f, -0.3f }, { x, 0.65f, 0.3f }, 0.07f };
        r.frame(1.0f / 60.0f);
        for (int k = 1; k < 4; ++k) {
            const glm::vec3 ba = caps[0].b - caps[0].a, p = r.s.x[size_t(k)];
            const float t = glm::clamp(glm::dot(p - caps[0].a, ba) / glm::dot(ba, ba), 0.0f, 1.0f);
            least = std::min(least, glm::distance(p, caps[0].a + ba * t));
        }
    }
    CHECK(least > 0.07f + 0.01f - 2e-3f);                        // (its own radius outside; the bone-length pass may take a millimetre)
}

TEST_CASE("sway: a garment stays outside the leg it hangs on, and does not ride up it", "[sway]") {
    Run r;
    people_caps::Capsule caps[people_caps::kCaps] = {};
    r.caps = caps;
    float in = 0.0f, up = 0.0f, swing = 0.0f;
    for (int i = 0; i < 600; ++i) {             // a dance: half a metre to and fro and up and down, twice a second
        const float a = float(i) / 60.0f * 12.566f;
        const glm::vec3 at{ 0.25f * std::sin(a), 0.08f * std::sin(2.0f * a), 0.25f * std::cos(0.7f * a) };
        r.pose(at);
        for (auto& c : caps) c = { r.t[0] + glm::vec3(-0.10f, 0.0f, 0.0f), r.t[3] + glm::vec3(-0.10f, -0.2f, 0.0f), 0.085f };      // the thigh, 10 cm behind the cloth
        r.frame(1.0f / 60.0f);
        for (size_t k = 1; k < 4; ++k) {
            const glm::vec3 off = r.s.x[k] - r.t[k];
            in = std::max(in, -off.x); up = std::max(up, off.y); swing = std::max(swing, glm::length(off));
        }
    }
    CHECK(in < 2e-3f);
    CHECK(up < sway::kRise + 0.02f);                  // (a swing outward lifts the hem on its arc)
    CHECK(swing > 0.03f);                       // it still swings
}

TEST_CASE("sway: clearance - what lies inside a capsule at rest is not thrown out of it", "[sway]") {
    Run r;
    people_caps::Capsule caps[people_caps::kCaps] = {};
    caps[0] = { { 0.03f, 1.0f, 0.0f }, { 0.03f, 0.6f, 0.0f }, 0.07f };      // the chain hangs 3 cm from its axis
    sway::fit_clearance(r.d, caps);
    r.caps = caps;
    r.pose({});
    r.frame(1.0f / 60.0f);
    for (int i = 0; i < 60; ++i) r.frame(1.0f / 60.0f);
    for (size_t i = 0; i < r.t.size(); ++i) CHECK(glm::distance(r.s.x[i], r.t[i]) < sway::kStand + 2e-3f);
}

TEST_CASE("sway: a teleport puts the chain back on its targets", "[sway]") {
    Run r;
    r.pose({});
    r.frame(1.0f / 60.0f);
    for (int i = 1; i <= 20; ++i) { r.pose({ 0.05f * float(i), 0.0f, 0.0f }); r.frame(1.0f / 60.0f); }
    r.pose({ 500.0f, 20.0f, -300.0f });
    r.frame(1.0f / 60.0f);
    for (size_t i = 0; i < r.t.size(); ++i) { CHECK(glm::distance(r.s.x[i], r.t[i]) < 1e-5f); CHECK(glm::length(r.s.v[i]) < 1e-6f); }
    CHECK(r.s.blend == 0.0f);
    // ... and a long pause (a frame of half a second) too
    r.pose({ 500.3f, 20.0f, -300.0f });
    r.frame(0.5f);
    for (size_t i = 0; i < r.t.size(); ++i) CHECK(glm::distance(r.s.x[i], r.t[i]) < 1e-5f);
}

TEST_CASE("sway: the same swing at 30, 60 and 144 frames a second", "[sway]") {
    auto run = [](float fps) {
        Run r;
        r.env.wind = { 3.0f, 0.0f, 1.0f };
        r.pose({});
        r.frame(1.0f / fps);
        const int n = int(std::lround(1.5f * fps));
        for (int i = 1; i <= n; ++i) {
            const float t = float(i) / fps;
            r.pose({ 0.25f * std::sin(t * 4.0f), 0.0f, 0.1f * t });      // a body swaying side to side and walking on
            r.frame(1.0f / fps);
        }
        return r.s.x[3] - r.t[3];
    };
    const glm::vec3 a = run(30.0f), b = run(60.0f), c = run(144.0f);
    CHECK(glm::length(b) > 0.01f);                               // (it is off its target: there is something to compare)
    CHECK(glm::distance(a, b) < 0.015f);
    CHECK(glm::distance(c, b) < 0.015f);
}

TEST_CASE("sway: nothing explodes - wild input stays finite and within the limit", "[sway]") {
    Run r;
    r.env.wind = { 40.0f, 0.0f, -25.0f };
    r.pose({});
    r.frame(1.0f / 60.0f);
    for (int i = 1; i <= 600; ++i) {
        const float t = float(i) / 60.0f;
        const glm::mat3 R = glm::mat3(glm::rotate(glm::mat4(1.0f), 3.0f * std::sin(t * 9.0f), glm::vec3(std::sin(t), 0.3f, std::cos(t * 1.7f))));
        r.pose({ std::sin(t * 13.0f), 0.5f * std::sin(t * 7.0f), std::cos(t * 11.0f) }, R);
        r.frame(i % 7 == 0 ? 0.11f : 1.0f / 60.0f);
        for (int k = 1; k < 4; ++k) {
            REQUIRE(std::isfinite(r.s.x[size_t(k)].x + r.s.x[size_t(k)].y + r.s.x[size_t(k)].z));
            REQUIRE(glm::distance(r.s.x[size_t(k)], r.t[size_t(k)]) < 0.3f * float(k) / 3.0f + 1e-3f);
        }
    }
}

namespace {
// A skirt: ten chains of three bones round the hips. ring: the neighbours joined, as the cook writes them.
std::string skirt_text(bool ring) {
    std::string text = "sway 1\n";
    for (int c = 0; c < 10; ++c) {
        const float a = float(c) * 0.6283185f;
        text += "chain " + std::to_string(96 + c * 3) + " 3 38 0.3 0.7 0.22 0.03 61441\n";
        for (int k = 0; k < 4; ++k) {
            const float r = 0.17f + 0.02f * float(k);
            text += "p " + std::to_string(r * std::cos(a)) + " " + std::to_string(1.0f - 0.13f * float(k)) + " " + std::to_string(r * std::sin(a)) + "  0 1 0 0 0 0 0 0\n";
        }
    }
    for (int c = 0; ring && c < 10; ++c) text += "ring " + std::to_string(c) + " " + std::to_string((c + 1) % 10) + "\n";
    return text;
}
// A walk in it: the thighs swing under the hips; `at` is where in the world, `anchored` as the engine does it.
struct Walk {
    sway::Def d;
    sway::State s;
    people_caps::Capsule rest[people_caps::kCaps] = {}, caps[people_caps::kCaps] = {};
    std::vector<glm::vec3> t;
    std::vector<glm::mat3> tilt;
    sway::Env env;
    explicit Walk(bool ring) {
        REQUIRE(sway::parse(skirt_text(ring), 1.0f, d));
        legs(rest, {}, 0.0f);
        sway::fit_clearance(d, rest);
        tilt.assign(d.p.size(), glm::mat3(1.0f));
        t.resize(d.p.size());
    }
    static void legs(people_caps::Capsule* c, glm::vec3 o, float swing) {
        for (int i = 0; i < people_caps::kCaps; ++i) c[i] = { o, o, 0.0f };
        c[0] = { o + glm::vec3(-0.09f, 0.95f, 0), o + glm::vec3(0.09f, 0.95f, 0), 0.092f };
        for (int k = 0; k < 2; ++k) {
            const float x = k ? 0.09f : -0.09f, a = k ? swing : -swing;
            const glm::vec3 hip(x, 0.95f, 0), knee = hip + 0.45f * glm::vec3(0, -std::cos(a), std::sin(a)), foot = knee + glm::vec3(0, -0.4f, 0);
            c[12 + k] = { o + hip, o + knee, 0.066f };
            c[14 + k] = { o + knee, o + foot, 0.045f };
        }
    }
    void frame(double time, float dt, glm::dvec3 at, bool anchored) {
        const glm::dvec3 w = at + glm::dvec3(0.0, 0.0, 1.4 * time);
        const glm::vec3 stands(w);                                       // (the engine's place of a person is a float)
        glm::vec3 o = stands;
        if (anchored) {
            if (!s.live) s.anchor = sway::anchor_at(stands);
            else if (glm::distance(stands, s.anchor) > sway::kAnchor) s.rebase(sway::anchor_at(stands));
            o = stands - s.anchor;
            env.phase = sway::gust_phase(s.anchor);
        }
        legs(caps, o, 0.45f * float(std::sin(time * 6.0)));
        for (size_t i = 0; i < t.size(); ++i) t[i] = d.p[i].rest + o;
        env.time = float(time);
        sway::step(d, s, t, tilt, caps, sway::kCapGrow, 1.0f, env, dt, true);
    }
    // how far the middle of the cloth between neighbours lies inside a thigh, at worst
    float inside() const {
        float worst = 0.0f;
        for (int c = 0; c < 10; ++c)
            for (int j = 1; j <= 3; ++j) {
                const glm::vec3 m = 0.5f * (s.x[size_t(c * 4 + j)] + s.x[size_t((c + 1) % 10 * 4 + j)]);
                for (int k = 12; k < 14; ++k) {
                    const glm::vec3 ba = caps[k].b - caps[k].a;
                    const float u = glm::clamp(glm::dot(m - caps[k].a, ba) / glm::dot(ba, ba), 0.0f, 1.0f);
                    worst = std::max(worst, caps[k].r - glm::distance(m, caps[k].a + ba * u));
                }
            }
        return worst;
    }
};
}  // namespace

TEST_CASE("sway: neighbours that are one cloth - read, joined, a bad ring refused", "[sway]") {
    sway::Def d;
    REQUIRE(sway::parse(skirt_text(true), 1.0f, d));
    CHECK(d.ties.size() == 30);
    std::string why;
    sway::Def bad;
    CHECK_FALSE(sway::parse(skirt_text(false) + "ring 0 10\n", 1.0f, bad, &why));
    CHECK_FALSE(sway::parse(skirt_text(false) + "ring 3 3\n", 1.0f, bad, &why));
    // an old file's full skirt is closed at load; one chain is not; a second set's ties point at its own joints
    sway::Def old, one;
    REQUIRE(sway::parse(skirt_text(false), 1.0f, old));
    sway::close_old_skirts(old);
    CHECK(old.ties.size() == 30);
    REQUIRE(sway::parse(kText, 1.0f, one));
    sway::close_old_skirts(one);
    CHECK(one.ties.empty());
    sway::append(one, d);
    CHECK(one.ties[0].a == d.ties[0].a + 4);
    CHECK(one.ties[0].chain == d.ties[0].chain + 1);
}

TEST_CASE("sway: a skirt is one cloth - it does not tear between chains and the legs stay under it", "[sway]") {
    float in[2] = {}, wide[2] = {};
    for (int ring = 0; ring < 2; ++ring) {
        Walk w(ring == 1);
        w.env.wind = { 3.0f, 0.0f, 1.0f };
        for (int i = 0; i < 600; ++i) {
            w.frame(double(i) / 60.0, 1.0f / 60.0f, glm::dvec3(0.0), true);
            if (i < 30) continue;
            in[ring] = std::max(in[ring], w.inside());
            for (int c = 0; c < 10; ++c)
                for (int j = 1; j <= 3; ++j) {
                    const size_t a = size_t(c * 4 + j), b = size_t((c + 1) % 10 * 4 + j);
                    wide[ring] = std::max(wide[ring], glm::distance(w.s.x[a], w.s.x[b]) / glm::distance(w.d.p[a].rest, w.d.p[b].rest));
                }
        }
    }
    INFO("inside a thigh: apart " << in[0] << " m, joined " << in[1] << " m; widest: apart " << wide[0] << ", joined " << wide[1]);
    CHECK(in[1] < 0.012f);
    CHECK(in[1] <= in[0]);
    CHECK(wide[1] < 1.25f);
    CHECK(wide[1] < wide[0]);
}

TEST_CASE("sway: far from the world's middle the cloth swings as it does there", "[sway]") {
    // (against the same walk at the middle; the places of the far walk are floats, as the engine's are)
    auto worst = [](double far, bool anchored) {
        Walk a(true), b(true);
        a.env.wind = b.env.wind = {};
        float m = 0.0f;
        for (int i = 0; i < 1200; ++i) {                                 // twenty seconds, 28 m: past an anchor's move
            a.frame(double(i) / 60.0, 1.0f / 60.0f, glm::dvec3(0.0), true);
            b.frame(double(i) / 60.0, 1.0f / 60.0f, glm::dvec3(far, 0.0, -far), anchored);
            for (size_t k = 0; k < a.t.size(); ++k) m = std::max(m, glm::distance(a.s.x[k] - a.t[k], b.s.x[k] - b.t[k]));
        }
        return m;
    };
    // The person's own place is a float and moves in grains out there (1 mm at 8 km, 4 mm at 40): the cloth hangs on that. The
    // same walk at the middle with its places rounded to the same grain shows what is the person's and what the cloth's.
    auto grains = [](double grain) {
        Walk a(true), b(true);
        float m = 0.0f;
        for (int i = 0; i < 1200; ++i) {
            const double time = double(i) / 60.0, z = 1.4 * time;
            a.frame(time, 1.0f / 60.0f, glm::dvec3(0.0), true);
            b.frame(time, 1.0f / 60.0f, glm::dvec3(0.0, 0.0, std::round(z / grain) * grain - z), true);
            for (size_t k = 0; k < a.t.size(); ++k) m = std::max(m, glm::distance(a.s.x[k] - a.t[k], b.s.x[k] - b.t[k]));
        }
        return m;
    };
    const float g8 = grains(1.0 / 1024.0), g40 = grains(1.0 / 256.0);
    const float km8 = worst(8192.0, true), km40 = worst(40960.0, true), raw40 = worst(40960.0, false);
    INFO("grain alone " << g8 << " / " << g40 << " m; 8 km " << km8 << " m, 40 km " << km40 << " m, 40 km without the anchor " << raw40 << " m");
    CHECK(km8 < g8 + 0.004f);
    CHECK(km40 < g40 + 0.004f);
    CHECK(km40 < 0.03f);
    CHECK(km40 <= raw40);
}

TEST_CASE("sway: the anchor's move is not seen", "[sway]") {
    Walk w(true);
    w.env.wind = { 4.0f, 0.0f, 2.0f };
    float jolt = 0.0f, usual = 0.0f;
    std::vector<glm::vec3> was;
    glm::vec3 anchor(0.0f);
    int moves = 0;
    for (int i = 0; i < 2400; ++i) {
        w.frame(double(i) / 60.0, 1.0f / 60.0f, glm::dvec3(2018.0, 23.0, 2667.0), true);
        std::vector<glm::vec3> off(w.t.size());
        for (size_t k = 0; k < off.size(); ++k) off[k] = w.s.x[k] - w.t[k];
        const bool moved = i > 0 && w.s.anchor != anchor;
        if (i > 60) for (size_t k = 0; k < off.size(); ++k) (moved ? jolt : usual) = std::max(moved ? jolt : usual, glm::distance(off[k], was[k]));
        moves += moved;
        anchor = w.s.anchor;
        was = off;
    }
    REQUIRE(moves >= 2);
    INFO("a frame's change at a move " << jolt << " m, at other frames " << usual << " m");
    CHECK(jolt <= usual * 1.1f);
}

TEST_CASE("sway: a joined skirt at 30, 60 and 144 frames, and with the far people's two steps", "[sway]") {
    auto run = [](int fps, int steps) {
        Walk w(true);
        w.env.wind = { 2.0f, 0.0f, 1.0f };
        w.env.steps_max = steps;
        for (int i = 0; i <= 3 * fps; ++i) w.frame(double(i) / fps, 1.0f / float(fps), glm::dvec3(0.0), true);
        std::vector<glm::vec3> o(w.t.size());
        for (size_t k = 0; k < o.size(); ++k) o[k] = w.s.x[k] - w.t[k];
        return o;
    };
    const auto a = run(60, sway::kStepsMax), b = run(30, sway::kStepsMax), c = run(144, sway::kStepsMax), far = run(30, sway::kStepsFar);
    float mb = 0.0f, mc = 0.0f, mf = 0.0f;
    for (size_t k = 0; k < a.size(); ++k) {
        mb = std::max(mb, glm::distance(a[k], b[k])); mc = std::max(mc, glm::distance(a[k], c[k])); mf = std::max(mf, glm::distance(a[k], far[k]));
    }
    INFO("against 60: 30 " << mb << ", 144 " << mc << ", 30 with two steps " << mf);
    CHECK(mb < 0.035f); CHECK(mc < 0.035f); CHECK(mf < 0.05f);
}

// The cost on the CPU (hidden: `vibe_tests "[.swaybench]"`): ten people, each a skirt of ten chains x three bones against
// five capsules, one frame of 1/60 s = two sub-steps - targets, step, blend, rows. The number in docs/ARCHITECTURE.md "Sway".
#include <chrono>
#include <cstdio>
TEST_CASE("sway: what ten near people cost", "[.swaybench]") {
    std::string text = "sway 1\n";
    for (int c = 0; c < 10; ++c) {
        const float a = float(c) * 0.628f, x = 0.16f * std::cos(a), z = 0.16f * std::sin(a);
        text += "chain " + std::to_string(96 + c * 3) + " 3 38 0.3 0.7 0.22 0.03 61441\n";
        for (int k = 0; k < 4; ++k)
            text += "p " + std::to_string(x) + " " + std::to_string(1.0f - 0.13f * float(k)) + " " + std::to_string(z) + "  1 0.5 2 0.3 3 0.2 0 0\n";
    }
    for (int c = 0; c < 10; ++c) text += "ring " + std::to_string(c) + " " + std::to_string((c + 1) % 10) + "\n";
    sway::Def d;
    REQUIRE(sway::parse(text, 1.0f, d));
    people_caps::Capsule caps[people_caps::kCaps] = {};
    caps[0] = { { -0.09f, 0.95f, 0.0f }, { 0.09f, 0.95f, 0.0f }, 0.09f };
    caps[12] = { { -0.09f, 0.95f, 0.0f }, { -0.09f, 0.5f, 0.0f }, 0.066f };
    caps[13] = { { 0.09f, 0.95f, 0.0f }, { 0.09f, 0.5f, 0.0f }, 0.066f };
    caps[14] = { { -0.09f, 0.5f, 0.0f }, { -0.09f, 0.1f, 0.0f }, 0.045f };
    caps[15] = { { 0.09f, 0.5f, 0.0f }, { 0.09f, 0.1f, 0.0f }, 0.045f };
    sway::fit_clearance(d, caps);
    const int kPeople = 10, kFrames = 2000;
    std::vector<sway::State> s(kPeople);
    std::vector<glm::vec4> rows = identity_rows(sway::kRows);
    std::vector<glm::vec3> t, pos;
    std::vector<glm::mat3> tilt;
    sway::Env env;
    env.wind = { 3.0f, 0.0f, 1.0f };
    double best = 1e9;
    for (int rep = 0; rep < 5; ++rep) {
        const auto t0 = std::chrono::steady_clock::now();
        for (int f = 0; f < kFrames; ++f) {
            const float time = float(f) / 60.0f;
            for (int p = 0; p < kPeople; ++p) {
                for (int j = 1; j <= 3; ++j) set_row(rows, j, glm::mat3(1.0f), { 0.2f * std::sin(time * 3.0f + float(p)), 0.0f, 0.02f * float(j) * std::sin(time * 7.0f) });
                sway::targets(d, rows, t);
                tilt.assign(t.size(), glm::mat3(1.0f));
                env.time = time;
                sway::step(d, s[size_t(p)], t, tilt, caps, sway::kCapGrow, 1.0f, env, 1.0f / 60.0f, true);
                sway::blended(s[size_t(p)], t, pos);
                sway::write_rows(d, pos, rows);
            }
        }
        best = std::min(best, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / kFrames);
    }
    std::printf("[sway bench] %d people x 30 bones, 5 capsules, 1/60 s: %.4f ms a frame (%.2f us a person)\n", kPeople, best, best * 1000.0 / kPeople);
    CHECK(best < 0.2);
}
