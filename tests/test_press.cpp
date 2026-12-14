// A scene's finger on a lift button (agent "press"): `act t press <button> [<s>]` parses (game/story_seq.h), its contact is a
// place cue, the tower's button anchors sit on the story lift's buttons (engine/tower.h), and a button's light follows the
// press and what the lift does (tower::Lamp). Tag [press].
#include "engine/tower.h"
#include "game/story_seq.h"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <fstream>
#include <sstream>
#include <string>

using namespace vibe;
namespace st = vibe::game::story;

namespace {
std::string slurp_col() {
    for (const char* r : { "assets/places/tower/tower.col", "../assets/places/tower/tower.col", "../../assets/places/tower/tower.col" }) {
        std::ifstream f(r, std::ios::binary);
        if (!f) continue;
        std::stringstream ss; ss << f.rdbuf();
        return ss.str();
    }
    return {};
}
}  // namespace

TEST_CASE("press: the act parses, its time and contact", "[press][story]") {
    const st::Seq S = st::parse("scene t\nlength 10\nactor ritler player at 0 0 0\nact 2 press lobby_call\nact 6 press car_button_33 1.2\n");
    REQUIRE(S.errors.empty());
    REQUIRE(S.actors.size() == 1);
    const st::Actor& A = S.actors[0];
    REQUIRE(A.acts.size() == 2);
    CHECK(A.acts[0].what == "press"); CHECK(A.acts[0].word == "lobby_call");
    CHECK(std::abs(st::press_time(A.acts[0]) - st::kPressTime) < 1e-5f);
    CHECK(std::abs(st::press_time(A.acts[1]) - 1.2f) < 1e-5f);
    CHECK(st::presses(A));
    CHECK(st::press_at(A, 1.9f).act == nullptr);
    const st::Press p = st::press_at(A, 2.45f);
    REQUIRE(p.act == &A.acts[0]);
    CHECK(std::abs(p.u - 0.5f) < 1e-4f);
    CHECK(st::press_at(A, 2.95f).act == nullptr);
    // the contacts are cues, in time order
    const std::vector<st::PlaceCue> c = st::place_cues(S, 0.0f, 10.0f);
    REQUIRE(c.size() == 2);
    CHECK(c[0].press); CHECK(c[0].door == "lobby_call");
    CHECK(std::abs(c[0].t - (2.0f + st::kPressIn * st::kPressTime)) < 1e-4f);
    CHECK(std::abs(c[1].t - (6.0f + st::kPressIn * 1.2f)) < 1e-4f);
    // wrong forms say so
    CHECK(!st::parse("actor a player at 0 0 0\nact 1 press\n").errors.empty());
    CHECK(!st::parse("actor a player at 0 0 0\nact 1 press lobby_call x\n").errors.empty());
    CHECK(!st::parse("actor a player at 0 0 0\nact 1 press lobby_call 0.1\n").errors.empty());
}

TEST_CASE("press: the button anchors sit on the story lift's buttons", "[press][tower][package]") {
    const std::string col = slurp_col();
    REQUIRE(!col.empty());
    const auto A = tower::parse_button_anchors(col, glm::vec3(0.0f));
    const auto B = tower::parse_buttons(col, glm::vec3(0.0f));
    struct Want { const char* name; int stop, kind, floor; };
    const Want want[] = { { "lobby_call", 0, 0, 0 }, { "car_button_L", 0, 1, 0 }, { "car_button_33", 0, 1, 1 },
                          { "floor_call", 1, 0, 1 }, { "car33_button_L", 1, 1, 0 }, { "car33_button_33", 1, 1, 1 } };
    for (const Want& w : want) {
        INFO(w.name);
        const tower::ButtonAnchor* a = tower::find_button(A, w.name);
        REQUIRE(a != nullptr);
        const int i = tower::button_of(B, a->p);
        REQUIRE(i >= 0);
        CHECK(B[size_t(i)].shaft == tower::kStoryShaft);
        CHECK(B[size_t(i)].stop == w.stop); CHECK(B[size_t(i)].kind == w.kind); CHECK(B[size_t(i)].floor == w.floor);
        CHECK(glm::dot(glm::vec2(a->n.x, a->n.z), B[size_t(i)].n) > 0.99f);      // (the same face)
        float yaw = 0.0f;
        const glm::vec3 s = tower::press_spot(*a, 0.0f, yaw);
        const glm::vec2 f(std::sin(yaw), -std::cos(yaw));
        CHECK(glm::dot(f, glm::vec2(a->p.x - s.x, a->p.z - s.z)) > 0.3f);       // (facing it, in front of it)
    }
}

TEST_CASE("press: a button's light follows the press and the lift", "[press][tower]") {
    // a call: lit at the press, out when its stop's doors stand open
    tower::Lamp L;
    tower::lamp_step(L, true, false, false, 0.1f); CHECK(!L.on);
    tower::lamp_press(L); CHECK(L.on);
    tower::lamp_step(L, true, false, false, 0.5f); CHECK(L.on);
    tower::lamp_step(L, true, true, false, 0.1f); CHECK(!L.on);
    // a car's floor button: lit through the ride, out when it is over
    tower::lamp_press(L);
    tower::lamp_step(L, false, true, false, 0.5f); CHECK(L.on);       // (the doors still shutting)
    tower::lamp_step(L, false, false, true, 3.0f); CHECK(L.on);       // (riding)
    tower::lamp_step(L, false, false, false, 0.1f); CHECK(!L.on);     // (arrived)
    // ... and never lit for ever
    tower::lamp_press(L);
    for (int i = 0; i < 300; ++i) tower::lamp_step(L, false, false, false, 0.1f);
    CHECK(!L.on);
}
