// Story scenes: the sequencer's file and timeline (src/game/story_seq.h) and the lizard (levels/city/code/story_lizard.h).
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include "story_lizard.h"      // (levels/city/code)
#include "game/story_seq.h"
#include "hotel_arrival.h"

#include <fstream>
#include <sstream>

using namespace vibe::game::story;
using Catch::Matchers::WithinAbs;

namespace {
std::string read(const char* p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream ss; ss << f.rdbuf();
    return ss.str();
}
const char* kSmall = R"(
scene test
length 10
anchor 100 200 90          # looking along +x
env hour 7 sun 4 -10 clouds 0.1 haze 2 dry
look motion_blur 1.5 grain 0.2
letterbox 0 2.39
letterbox 8 off 1
fade 0 1 black in
fade 9 1 white out
card 1 5 1 A title card
shot 0
  key 0 pos 0 1 0  look 0 1 10  mm 50 focus 4 fstop 2
  key 4 pos 0 2 0  look 0 1 10  mm 100
shot 5 smooth handheld 0.5 back 0.8 -80 9 key 0.3 fill 2.5
  key 5 pos @car 0 3 -10  look @car 0 1 0  mm 35 focus @car
  key 9 pos @car 0 6 -20  look @car 0 1 0
actor car bus path 0 0 0  0 0 100 speed 10 start 2
actor liz lizard at 1 0 1 yaw 0
  act 1 head 30 0.5
  act 2 walk 0.1 1
music 3 levels/city/story/x.ogg vol 0.5 fade 2
sound 4 tyre_roll follow @car vol 0.8 ref 24 loop until 9
)";
}  // namespace

TEST_CASE("story: a scene file is read; its words and errors", "[story]") {
    const Seq S = parse(kSmall);
    INFO((S.errors.empty() ? std::string() : S.errors.front()));
    CHECK(S.errors.empty());
    CHECK(S.name == "test");
    CHECK_THAT(S.length, WithinAbs(10.0, 1e-6));
    CHECK_THAT(S.heading, WithinAbs(90.0, 1e-6));
    CHECK(S.env.dry);
    CHECK_THAT(S.env.sun_az, WithinAbs(-10.0, 1e-6));
    CHECK_THAT(S.look_v("motion_blur", 0.0f), WithinAbs(1.5, 1e-6));
    REQUIRE(S.shots.size() == 2);
    CHECK(S.shots[1].smooth);
    CHECK_THAT(S.shots[1].handheld, WithinAbs(0.5, 1e-6));
    CHECK_THAT(S.shots[1].back, WithinAbs(0.8, 1e-6));              // (the shot's own back light: strength, azimuth, elevation)
    CHECK_THAT(S.shots[1].back_az, WithinAbs(-80.0, 1e-6));
    CHECK_THAT(S.shots[1].back_el, WithinAbs(9.0, 1e-6));
    CHECK(S.shots[0].back == 0.0f);
    CHECK_THAT(S.shots[1].key, WithinAbs(0.3, 1e-6));               // (the key's strength in this shot)
    CHECK(S.shots[0].key < 0.0f);
    CHECK_THAT(S.shots[1].fill, WithinAbs(2.5, 1e-6));              // (and the fill's)
    CHECK(S.shots[0].fill < 0.0f);
    REQUIRE(S.actors.size() == 2);
    CHECK(S.shots[1].keys[0].pos.actor == 0);           // @car resolved to its index
    CHECK(S.shots[1].keys[0].focus_actor == 0);
    CHECK(S.actors[1].acts.size() == 2);
    CHECK(S.cards.size() == 1);
    CHECK(S.cards[0].text == "A title card");
    REQUIRE(S.cues.size() == 2);
    CHECK(S.cues[1].follow == 0);
    CHECK(S.cues[1].loop);
    CHECK_THAT(S.cues[1].ref, WithinAbs(24.0, 1e-6));               // (a placed sound's own reference distance)
    // mistakes are named with their line
    const Seq bad = parse("scene x\nlength 3\nshot 0\n  key 0 pos 1 2\nfrobnicate 3\nactor a bus\n  act 1 walk 1 1\nkey 2 pos @nobody 0 0 0 look 0 0 1\n");
    CHECK(bad.errors.size() >= 3);
}

TEST_CASE("story: the intro's file is read without an error", "[story]") {
    const std::string text = read("levels/city/story/intro.seq");
    REQUIRE_FALSE(text.empty());
    const Seq S = parse(text);
    for (const auto& e : S.errors) WARN(e);
    CHECK(S.errors.empty());
    CHECK(S.shots.size() >= 3);
    CHECK(S.actor("bus") >= 0);
    CHECK(S.actor("lizard") >= 0);
    CHECK(S.cards.size() == 2);                 // (the date and place; the title at the end)
    CHECK(S.length > 70.0f);
}

TEST_CASE("story: letterbox, fades and cards over time", "[story]") {
    const Seq S = parse(kSmall);
    const float sa = 16.0f / 9.0f;
    CHECK_THAT(letterbox_aspect(S, 1.0f, sa), WithinAbs(2.39, 1e-4));
    CHECK_THAT(bar_share(2.39f, sa), WithinAbs(0.5 * (1.0 - sa / 2.39), 1e-5));
    CHECK(letterbox_aspect(S, 9.5f, sa) == 0.0f);                       // off after its fade
    glm::vec3 c;
    CHECK_THAT(fade_level(S, 0.0f, c), WithinAbs(1.0, 1e-5));           // black at the start ...
    CHECK_THAT(fade_level(S, 1.5f, c), WithinAbs(0.0, 1e-5));           // ... gone after a second
    CHECK(fade_level(S, 9.5f, c) > 0.3f);
    CHECK(c.x > 0.9f);                                                   // to white at the end
    CHECK(card_alpha(S.cards[0], 0.5f) == 0.0f);
    CHECK_THAT(card_alpha(S.cards[0], 3.0f), WithinAbs(1.0, 1e-5));
    CHECK(card_alpha(S.cards[0], 4.6f) < 0.5f);
}

TEST_CASE("story: a typed card - its letters' times, the pauses, how many show", "[story]") {
    const Seq S = parse("scene t\nlength 12\ncard 2 10 1.3 typed 15 December 2026 - North West Island\ncard 1 3 1 typed sideways\n");
    REQUIRE(S.errors.empty());
    REQUIRE(S.cards.size() == 2);
    const Card& C = S.cards[0];
    CHECK(C.text == "December 2026 - North West Island");
    CHECK_THAT(C.cps, WithinAbs(15.0, 1e-5));
    CHECK(S.cards[1].cps == 0.0f);                                   // ("typed" without a number is the text)
    CHECK(S.cards[1].text == "typed sideways");
    const std::vector<float> T = typed_times(C);
    REQUIRE(T.size() == C.text.size());
    CHECK_THAT(T[0], WithinAbs(kTypedLead, 1e-5));
    float most = 0.0f;
    for (size_t i = 1; i < T.size(); ++i) {
        const float dt = T[i] - T[i - 1];
        CHECK(dt >= 0.6f / 15.0f - 1e-4f);                           // an uneven hand, never faster than 1.4 x the beat
        if (C.text[i - 1] != '6' && C.text[i - 1] != '-') most = std::max(most, dt);
    }
    CHECK(most < 1.7f / 15.0f);
    const size_t after_year = C.text.find("2026") + 4, after_dash = C.text.find('-') + 1;
    CHECK(T[after_year] - T[after_year - 1] > kTypedNumberPause);    // a breath after the year ...
    CHECK(T[after_dash] - T[after_dash - 1] > kTypedDashPause);      // ... and after the dash
    // the rate: ~12 - 18 keys a second over the plain letters; all of it there well before the fade begins
    const float plain = T.back() - T.front() - kTypedNumberPause - kTypedDashPause;
    const float cps = float(T.size() - 1) / plain;
    CHECK(cps > 12.0f); CHECK(cps < 18.0f);
    CHECK(C.t0 + T.back() < C.t1 - C.fade - 1.5f);
    CHECK(typed_count(C, 2.0f + kTypedLead - 0.01f) == 0);
    CHECK(typed_count(C, 2.0f + kTypedLead + 0.001f) == 1);
    CHECK(typed_count(C, 9.0f) == C.text.size());
    CHECK(typed_count(S.cards[1], 1.5f) == S.cards[1].text.size());      // (an untyped card: all of it)
    CHECK(card_alpha(C, 2.25f) > 0.5f);                                  // (a typed card is there at once - its cursor)
}

TEST_CASE("story: a vehicle's heading on its rails turns smoothly through the corners", "[story]") {
    // a 4 m polyline round a circle of 200 m: rail_at's segment yaw steps at every corner, rail_heading does not
    std::vector<glm::vec3> pts;
    for (int k = 0; k <= 60; ++k) { const float a = float(k) * 0.02f; pts.emplace_back(200.0f * std::sin(a), 0.0f, -200.0f * std::cos(a) + 200.0f); }
    float worst_seg = 0.0f, worst_new = 0.0f, prev_seg = rail_at(pts, 20.0f).yaw, prev_new = rail_heading(pts, 20.0f, 3.8f, 0.0f);
    for (float d = 20.1f; d < 200.0f; d += 0.4f) {            // (24 m/s at 60 frames a second)
        const float ys = rail_at(pts, d).yaw, yn = rail_heading(pts, d, 3.8f, 0.0f);
        worst_seg = std::max(worst_seg, std::abs(ys - prev_seg)); worst_new = std::max(worst_new, std::abs(yn - prev_new));
        prev_seg = ys; prev_new = yn;
    }
    CHECK(worst_seg > 0.019f);                // (a whole corner's turn in one frame)
    CHECK(worst_new < 0.003f);                // (about the even turn per frame: 0.4 / 200 = 0.002)
}

TEST_CASE("story: the camera between keys; a cut; an actor's frame; the lens", "[story]") {
    const Seq S = parse(kSmall);
    // (the scene's places on flat ground at height 0; the car's frame at its rail position)
    auto car_at = [&](float t) {
        std::vector<glm::vec3> pts{ scene_point(S, glm::vec3(0, 0, 0), {}), scene_point(S, glm::vec3(0, 0, 100), {}) };
        return rail_at(pts, (t - 2.0f) * 10.0f);
    };
    float now = 0.0f;
    auto resolve = [&](const Place& p) {
        if (p.actor == 0) { const RailPose r = car_at(now); Frame f; f.o = r.p; f.yaw = r.yaw; return f.at(p.p); }
        return scene_point(S, p.p, {});
    };
    now = 2.0f;
    CamOut a = camera_at(S, now, resolve);
    REQUIRE(a.valid);
    CHECK(a.shot == 0);
    CHECK_THAT(a.eye.y, WithinAbs(1.5, 0.05));                          // half way up
    CHECK_THAT(a.eye.x, WithinAbs(100.0, 1e-3));                         // (the anchor)
    CHECK_THAT(a.mm, WithinAbs(75.0, 2.0));
    CHECK_THAT(a.focus, WithinAbs(5.72, 0.05));                         // (4 m to the second key's, the distance to its look, 10.05: half way in 1 / distance)
    // the anchor's heading 90: forward is +x
    CHECK(a.target.x > a.eye.x + 9.0f);
    now = 7.0f;
    const CamOut b = camera_at(S, now, resolve);
    CHECK(b.shot == 1);
    const RailPose r = car_at(now);
    CHECK(glm::length(b.eye - (r.p + glm::vec3(0, 4.5f, 0) - glm::vec3(1, 0, 0) * 15.0f)) < 2.0f);    // behind the car, eased
    CHECK(b.target.x > b.eye.x);
    // a focal length on a 36 mm wide picture: 90 mm sees 22.6 degrees across
    const float v = fov_of_mm(90.0f, 16.0f / 9.0f);
    CHECK_THAT(2.0 * std::atan(std::tan(glm::radians(v) * 0.5) * 16.0 / 9.0), WithinAbs(glm::radians(22.62), 1e-3));
    CHECK(coc_inf_share(90.0f, 2.0f, 1.5f) > coc_inf_share(90.0f, 4.0f, 1.5f));
    CHECK(coc_inf_share(35.0f, 2.0f, 1.5f) < coc_inf_share(90.0f, 2.0f, 1.5f));
    CHECK(coc_inf_share(90.0f, 0.0f, 1.5f) == 0.0f);
}

TEST_CASE("story: the lizard's tongue leaves the mouth downward at every head pitch", "[story]") {
    for (float deg = -30.0f; deg <= 45.0f; deg += 5.0f) {
        const glm::mat4 H = glm::rotate(glm::mat4(1.0f), 0.7f, glm::vec3(0, 1, 0)) * glm::rotate(glm::mat4(1.0f), glm::radians(deg), glm::vec3(1, 0, 0));
        const float rel = liz_tongue_pitch(H);
        CHECK(rel <= 0.0f);                                              // never over the head's own axis
        CHECK(rel >= glm::radians(-40.0f) - 1e-4f);
        // the tongue's own forward in the world: under the level while the head is raised less than 33 degrees
        const glm::vec3 f = glm::vec3(H * glm::rotate(glm::mat4(1.0f), rel, glm::vec3(1, 0, 0)) * glm::vec4(0, 0, -1, 0));
        if (deg <= 32.0f) CHECK(f.y < -0.10f);
        else CHECK(f.y < std::sin(glm::radians(deg - 39.0f)));       // (past that: 40 degrees under the head)
    }
    // in a pose: the tip (2.2 cm out) is never higher than the snout while the lizard peeks with its head raised
    Lizard L; L.peek = true; L.tongue_t = 0.10f;
    const LizardPose P = lizard_pose(L);
    const glm::vec3 root = glm::vec3(P.part[liz::kTongue] * glm::vec4(0, 0, 0, 1));
    const glm::vec3 tip = glm::vec3(P.part[liz::kTongue] * glm::vec4(0, 0, -0.0223f * liz::kS, 1));
    CHECK(P.tongue > 0.9f);
    CHECK(tip.y < root.y);
}

TEST_CASE("story: the lizard walks the distance asked, darts, flicks its tongue", "[story]") {
    std::vector<LizardAct> acts;
    auto act = [&](float t, const char* w, float a, float b) { LizardAct x; x.t = t; x.what = w; x.a = a; x.b = b; acts.push_back(x); };
    act(0.5f, "tongue", 0, 0);
    act(1.0f, "walk", 0.05f, 1.5f);
    act(4.0f, "head", 30.0f, 0.5f);
    act(5.0f, "dart", 90.0f, 0.8f);
    Lizard L; L.yaw = 0.0f;
    auto flat = [](float, float) { return 0.0f; };
    bool tongue_out = false;
    float t = 0.0f;
    for (; t < 3.9f; t += 1.0f / 120.0f) {
        lizard_step(L, acts, 1.0f / 120.0f, flat);
        if (lizard_pose(L).tongue > 0.5f) tongue_out = true;
    }
    CHECK(tongue_out);
    CHECK_THAT(-L.pos.z, WithinAbs(0.05, 0.01));                        // 5 cm forward (yaw 0 looks along -z)
    CHECK(L.speed < 0.01f);
    for (; t < 5.0f; t += 1.0f / 120.0f) lizard_step(L, acts, 1.0f / 120.0f, flat);
    // the head turned to its right: the head part's forward has turned toward +x
    const LizardPose P = lizard_pose(L);
    const glm::vec3 hf = -glm::vec3(P.part[liz::kHead][2]);
    CHECK(hf.x > 0.3f);
    for (; t < 6.5f; t += 1.0f / 120.0f) lizard_step(L, acts, 1.0f / 120.0f, flat);
    CHECK(L.pos.x > 0.6f);                                               // darted off to its right, 0.8 m
    CHECK_THAT(L.yaw, WithinAbs(glm::radians(90.0f), 1e-3));
}

TEST_CASE("story: the lizard's push-up lifts its chest; its tail swings after a turn and comes round", "[story]") {
    std::vector<LizardAct> acts;
    auto act = [&](float t, const char* w, float a, float b) { LizardAct x; x.t = t; x.what = w; x.a = a; x.b = b; acts.push_back(x); };
    act(0.5f, "bob", 1.0f, 0.6f);
    act(2.0f, "dart", 120.0f, 0.3f);
    Lizard L; L.yaw = 0.0f;
    auto flat = [](float, float) { return 0.0f; };
    float t = 0.0f;
    for (; t < 0.4f; t += 1.0f / 120.0f) lizard_step(L, acts, 1.0f / 120.0f, flat);
    const float head_rest = glm::vec3(lizard_pose(L).part[liz::kHead][3]).y;
    for (; t < 0.8f; t += 1.0f / 120.0f) lizard_step(L, acts, 1.0f / 120.0f, flat);      // (the middle of the push-up)
    CHECK(glm::vec3(lizard_pose(L).part[liz::kHead][3]).y > head_rest + 0.004f);
    for (; t < 2.12f; t += 1.0f / 120.0f) lizard_step(L, acts, 1.0f / 120.0f, flat);     // (just after the dart's turn)
    CHECK(std::abs(L.tail_yaw[liz::kTails - 1] - L.yaw) > glm::radians(20.0f));          // the tip still points the old way
    for (; t < 3.5f; t += 1.0f / 120.0f) lizard_step(L, acts, 1.0f / 120.0f, flat);
    CHECK(std::abs(L.tail_yaw[liz::kTails - 1] - L.yaw) < glm::radians(2.0f));           // and has come round
}

TEST_CASE("story: the lizard lies on the surface - pitched up a slope, its tail down a dome's side", "[story]") {
    // a slope rising forward (yaw 0 looks along -z): 0.3 m a metre
    Lizard L; L.yaw = 0.0f;
    auto slope = [](float, float z) { return -0.3f * z; };
    std::vector<LizardAct> none;
    lizard_step(L, none, 1.0f / 60.0f, slope);
    const LizardPose P = lizard_pose(L, slope);
    const glm::vec3 head = glm::vec3(P.part[liz::kHead][3]), body = glm::vec3(P.part[liz::kBody][3]);
    CHECK(head.y > body.y + 0.012f);                                    // the trunk follows the slope (flat: +0.019 m at most)
    CHECK(head.y - slope(head.x, head.z) < 0.03f);                      // ... and the head is not in the air over it
    // a dome (the stone's top) - the body on its crown, the tail's tip on its falling side, not in the air past it
    auto dome = [](float x, float z) { return 0.10f - 3.0f * (x * x + z * z); };
    Lizard D; D.yaw = 0.0f;
    lizard_step(D, none, 1.0f / 60.0f, dome);
    const LizardPose Q = lizard_pose(D, dome);
    const glm::vec3 tip = glm::vec3(Q.part[liz::kTail1 + liz::kTails - 1] * glm::vec4(0.0f, 0.0f, 0.03f, 1.0f));
    CHECK(tip.y - dome(tip.x, tip.z) < 0.012f);                         // (level, it hung 4 cm over the dome)
    CHECK(tip.y - dome(tip.x, tip.z) > -0.006f);
    // flat ground: as before
    auto flat = [](float, float) { return 0.0f; };
    Lizard F; lizard_step(F, none, 1.0f / 60.0f, flat);
    CHECK_THAT(glm::vec3(lizard_pose(F, flat).part[liz::kBody][3]).y, WithinAbs(glm::vec3(lizard_pose(F).part[liz::kBody][3]).y, 1e-4));
}

TEST_CASE("story: seated people - a passenger's look, the player's seat", "[story]") {
    const Seq S = parse("scene t\nlength 5\nactor bus bus path 0 0 0  0 0 100 speed 10\nactor r player at @bus 0.85 1.06 0.6 yaw 12\n"
                        "actor p passenger at @bus -0.4 1.06 2.2 look 37\nshot 0\n  key 0 pos @bus 0 1.7 0 look @bus 0.8 1.5 1.5 focus @r\n");
    for (const auto& e : S.errors) WARN(e);
    CHECK(S.errors.empty());
    REQUIRE(S.actors.size() == 3);
    CHECK(S.actors[1].kind == "player");
    CHECK(S.actors[1].at.actor == 0);
    CHECK(S.actors[2].look == 37);
    CHECK(S.actors[1].look == -1);
    CHECK_FALSE(parse("scene t\nlength 5\nactor p passenger at 0 0 0 look 300\nshot 0\n key 0 pos 0 1 0 look 0 1 1\n").errors.empty());
}

TEST_CASE("story: the player's outfit and his held look (gaze) - the keys, the acts, the look over time", "[story]") {
    const Seq S = parse("scene t\nlength 30\nactor bus bus path 0 0 0  0 0 100 speed 10\n"
                        "actor r player at @bus 0.85 1.06 0.6 yaw 12 outfit uniform gaze 60 -10\n"
                        "  act 10 gaze 70 -14 2\n  act 20 gaze off\n  act 25 gaze -30 5 0\n"
                        "shot 0\n  key 0 pos @bus 0 1.7 0 look @bus 0.8 1.5 1.5 focus @r\n");
    for (const auto& e : S.errors) WARN(e);
    CHECK(S.errors.empty());
    REQUIRE(S.actors.size() == 2);
    const Actor& A = S.actors[1];
    CHECK(A.outfit == "uniform");
    CHECK(A.has_gaze);
    CHECK_THAT(A.gaze_yaw, WithinAbs(60.0, 1e-6));
    CHECK_THAT(A.gaze_pitch, WithinAbs(-10.0, 1e-6));
    REQUIRE(A.acts.size() == 3);
    CHECK(A.acts[1].off);
    CHECK_THAT(A.acts[2].c, WithinAbs(0.0, 1e-6));
    // held from the start
    Gaze g = gaze_at(A, 0.0f);
    CHECK_THAT(g.w, WithinAbs(1.0, 1e-6));
    CHECK_THAT(g.yaw, WithinAbs(60.0, 1e-6));
    // a turn on cue: eased over its 2 s, half way at the middle, there at the end, held after
    CHECK_THAT(gaze_at(A, 9.99f).yaw, WithinAbs(60.0, 1e-6));
    CHECK_THAT(gaze_at(A, 11.0f).yaw, WithinAbs(65.0, 1e-4));
    CHECK_THAT(gaze_at(A, 11.0f).pitch, WithinAbs(-12.0, 1e-4));
    CHECK(gaze_at(A, 10.5f).yaw < 65.0f);
    CHECK_THAT(gaze_at(A, 15.0f).yaw, WithinAbs(70.0, 1e-6));
    // let go over kGazeBlend: the weight goes, the way stays where it was
    g = gaze_at(A, 20.0f + kGazeBlend * 0.5f);
    CHECK_THAT(g.w, WithinAbs(0.5, 1e-4));
    CHECK_THAT(g.yaw, WithinAbs(70.0, 1e-6));
    CHECK_THAT(gaze_at(A, 24.0f).w, WithinAbs(0.0, 1e-6));
    // from nothing, at once (0 s): only the weight comes in, the way is the new one
    g = gaze_at(A, 25.0f);
    CHECK_THAT(g.w, WithinAbs(1.0, 1e-6));
    CHECK_THAT(g.yaw, WithinAbs(-30.0, 1e-6));
    CHECK_THAT(g.pitch, WithinAbs(5.0, 1e-6));
    // an actor without any: no look
    CHECK_THAT(gaze_at(S.actors[0], 5.0f).w, WithinAbs(0.0, 1e-6));
    // mistakes are errors with their line
    CHECK_FALSE(parse("scene t\nlength 5\nactor r player at 0 0 0 gaze 60\nshot 0\n key 0 pos 0 1 0 look 0 1 1\n").errors.empty());
    CHECK_FALSE(parse("scene t\nlength 5\nactor r player at 0 0 0\n act 1 gaze 60\nshot 0\n key 0 pos 0 1 0 look 0 1 1\n").errors.empty());
    CHECK_FALSE(parse("scene t\nlength 5\nactor r player at 0 0 0\n act 1 gaze off -1\nshot 0\n key 0 pos 0 1 0 look 0 1 1\n").errors.empty());
    // the intro: Ritler in his uniform, looking out of the window
    const Seq I = parse(read("levels/city/story/intro.seq"));
    REQUIRE(I.actor("ritler") >= 0);
    const Actor& R = I.actors[size_t(I.actor("ritler"))];
    CHECK(R.outfit == "uniform");
    const Gaze rg = gaze_at(R, 18.0f);
    CHECK(rg.w > 0.99f);
    CHECK((rg.yaw >= 50.0f && rg.yaw <= 70.0f));
    CHECK(rg.pitch < 0.0f);
}

TEST_CASE("story: a focus pull from one actor to another between two keys", "[story]") {
    using namespace vibe::game::story;
    const Seq S = parse("scene t\nlength 6\nactor a stone at 0 0 1\nactor b bus at 0 0 100\n"
                        "shot 0\n key 0 pos 0 1 0 look 0 1 10 focus @a\n key 2 pos 0 1 0 look 0 1 10 focus @a\n"
                        " key 4 pos 0 1 0 look 0 1 10 focus @b\n key 6 pos 0 1 0 look 0 1 10 focus @b\n");
    REQUIRE(S.errors.empty());
    auto resolve = [&](const Place& p) { return scene_point(S, p.p, {}); };
    auto dist = [](int a) { return a == 0 ? 1.0f : 100.0f; };
    CHECK_THAT(camera_at(S, 1.0f, resolve, dist).focus, Catch::Matchers::WithinAbs(1.0, 1e-4));      // (held on the first)
    const float mid = camera_at(S, 3.0f, resolve, dist).focus;                                         // (half way through the pull)
    CHECK_THAT(mid, Catch::Matchers::WithinAbs(1.0 / (0.5 * (1.0 + 0.01)), 1e-3));                     // (even in 1 / distance: 1.98 m, not 50)
    CHECK(camera_at(S, 2.5f, resolve, dist).focus < mid);
    CHECK_THAT(camera_at(S, 5.0f, resolve, dist).focus, Catch::Matchers::WithinAbs(100.0, 1e-2));    // (held on the second)
}

TEST_CASE("story: a scene starts only for a player on foot, alone, on home's chart", "[story]") {
    // (2026-12-13 review: started in a LAN game the intro's hour, season and still weather became every player's; from a far
    //  chart it played at its anchor's numbers on the wrong chart; from a bar stool the stool's keys still ran under it)
    CHECK(refusal(Busy{}) == nullptr);
    for (int i = 0; i < 8; ++i) {
        Busy b;
        (i == 0 ? b.driving : i == 1 ? b.riding : i == 2 ? b.flying : i == 3 ? b.talking : i == 4 ? b.seated : i == 5 ? b.in_bed : i == 6 ? b.in_session : b.off_home) = true;
        INFO("reason " << i);
        const char* why = refusal(b);
        REQUIRE(why != nullptr);
        CHECK(std::string(why).size() > 8);
    }
    Busy both; both.flying = true; both.in_session = true;            // (the aircraft's line first: it is what he can do something about)
    CHECK(std::string(refusal(both)).find("AIRCRAFT") != std::string::npos);
}

// ---- part 2 of the intro (2026-12-13): the light and weather on cue, a bus that pulls up, the player on his feet ----
TEST_CASE("story: env at - the light and weather from a time on; lightning; a fade out holds until a later in", "[story]") {
    const Seq S = parse("scene t\nlength 30\nenv hour 6.2 sun 2.4 30 clouds 0.04 haze 2.3 dry\n"
                        "env at 20 hour 6.2 sun 2.4 30 dry\nenv at 10 hour 23.5 clouds 1 haze 2 rain 0.8 exposure 0.9\n"
                        "lightning 14\nlightning 12\nfade 9 1 white out\nfade 11 1 white in\nfade 28 1 black out\n"
                        "shot 0\n key 0 pos 0 1 0 look 0 1 1\n");
    for (const auto& e : S.errors) WARN(e);
    REQUIRE(S.errors.empty());
    REQUIRE(S.envs.size() == 2);
    CHECK(S.envs[0].t == 10.0f);                                   // in time order, whatever the file's
    CHECK(env_index(S, 5.0f) == -1);
    CHECK(env_index(S, 10.0f) == 0);
    CHECK(env_index(S, 25.0f) == 1);
    CHECK(env_now(S, 5.0f).dry);
    CHECK_THAT(env_now(S, 12.0f).rain, WithinAbs(0.8, 1e-5));
    CHECK_THAT(env_now(S, 12.0f).hour, WithinAbs(23.5, 1e-5));
    CHECK(env_now(S, 12.0f).sun_elev < -90.0f);                    // no `sun`: the clock's own
    CHECK_FALSE(env_now(S, 12.0f).dry);
    CHECK(env_now(S, 22.0f).rain == 0.0f);
    CHECK_THAT(env_now(S, 12.0f).exposure, WithinAbs(0.9, 1e-5));
    CHECK(env_now(S, 22.0f).exposure < -50.0f);                     // (none given: the scene's `look exposure`)
    CHECK((S.lightning.size() == 2 && S.lightning[0] == 12.0f));
    glm::vec3 c;
    CHECK(fade_level(S, 8.9f, c) == 0.0f);
    CHECK_THAT(fade_level(S, 10.5f, c), WithinAbs(1.0, 1e-5));     // white, held between the out and the in
    CHECK(c.x > 0.9f);
    CHECK_THAT(fade_level(S, 11.5f, c), WithinAbs(0.5, 1e-5));     // coming back
    CHECK(fade_level(S, 13.0f, c) == 0.0f);                         // ... and gone: the scene goes on
    CHECK_THAT(fade_level(S, 29.5f, c), WithinAbs(1.0, 1e-5));     // the last out stays
    CHECK(c.x < 0.1f);
    CHECK_FALSE(parse("scene t\nlength 5\nenv at x hour 3\nshot 0\n key 0 pos 0 1 0 look 0 1 1\n").errors.empty());
    CHECK_FALSE(parse("scene t\nlength 5\nenv at 2 storm\nshot 0\n key 0 pos 0 1 0 look 0 1 1\n").errors.empty());
}

TEST_CASE("story: a bus pulls up, stands with its doors open and drives on; not in the scene before its start", "[story]") {
    const Seq S = parse("scene t\nlength 30\nshot 0\n key 0 pos 0 1 0 look 0 1 1\n"
                        "actor m mark at 5 0 5 level 66 yaw 0\n"
                        "actor b bus path @m 0 0 0 @m 0 0 100 speed 8 start 10\n"
                        " act 12 speed 0 2\n act 14.5 doors 1\n act 15.5 doors 0\n act 16 speed 6 3\n"
                        "actor c bus road south 1.7 -800 -676 by m speed 24 start 3\n"
                        "music_vol 4 0.4 fade 1.5\nduck 6 0.3 fade 1.2\nduck 9 7\nhandover @m 1 0.2 2 yaw -90\n");
    for (const auto& e : S.errors) WARN(e);
    REQUIRE(S.errors.empty());
    const Actor& M = S.actors[size_t(S.actor("m"))];
    CHECK((M.kind == "mark" && M.has_level && M.level == 66.0f));
    const Actor& B = S.actors[size_t(S.actor("b"))];
    CHECK(rail_run(B, 9.0f).dist < 0.0f);                           // before its start
    CHECK_THAT(rail_run(B, 11.0f).dist, WithinAbs(8.0, 1e-4));
    CHECK_THAT(rail_run(B, 12.0f).dist, WithinAbs(16.0, 1e-4));
    CHECK_THAT(rail_run(B, 13.0f).dist, WithinAbs(16.0 + 6.0, 1e-4));   // braking evenly: 8 -> 4 m/s in the first second
    CHECK_THAT(rail_run(B, 13.0f).speed, WithinAbs(4.0, 1e-4));
    CHECK_THAT(rail_run(B, 14.0f).dist, WithinAbs(24.0, 1e-4));    // stopped after 8 m of braking
    CHECK(rail_run(B, 15.0f).speed == 0.0f);
    CHECK_THAT(rail_run(B, 16.0f).dist, WithinAbs(24.0, 1e-4));    // it stands
    CHECK_THAT(rail_run(B, 19.0f).dist, WithinAbs(24.0 + 9.0, 1e-4));   // 0 -> 6 m/s in three seconds
    CHECK_THAT(rail_run(B, 20.0f).dist, WithinAbs(24.0 + 9.0 + 6.0, 1e-4));
    CHECK_THAT(rail_run(B, 20.0f).speed, WithinAbs(6.0, 1e-4));
    CHECK_FALSE(doors_open(B, 14.0f));
    CHECK(doors_open(B, 15.0f));
    CHECK_FALSE(doors_open(B, 15.6f));
    CHECK(act_value(B, "dust", 5.0f, 1.0f) == 1.0f);                // (none said: the scene's)
    CHECK(act_value(B, "speed", 13.0f, 9.0f) == 0.0f);              // (the last act of that word whose time has come)
    CHECK(act_value(B, "speed", 17.0f, 9.0f) == 6.0f);
    // a road's metres counted from the point nearest an actor
    const Actor& C = S.actors[size_t(S.actor("c"))];
    CHECK((C.road == "south" && C.road_by == "m" && C.road_s0 == -800.0f && C.road_s1 == -676.0f));
    CHECK_THAT(rail_run(C, 4.0f).dist, WithinAbs(24.0, 1e-4));     // (no speed acts: as before)
    CHECK_FALSE(parse("scene t\nlength 5\nactor c bus road south 1 0 9 by nobody speed 5\nshot 0\n key 0 pos 0 1 0 look 0 1 1\n").errors.empty());
    // the music's volume on cue; where the player plays on
    bool vol = false;
    for (const Cue& q : S.cues) vol = vol || (q.kind == 3 && q.t == 4.0f && q.vol == 0.4f && q.fade == 1.5f);
    CHECK(vol);
    bool duck = false, back = false;                                 // (the mix's gain on cue; never over 1)
    for (const Cue& q : S.cues) { duck = duck || (q.kind == 4 && q.t == 6.0f && q.vol == 0.3f && q.fade == 1.2f); back = back || (q.kind == 4 && q.t == 9.0f && q.vol == 1.0f); }
    CHECK((duck && back));
    CHECK((S.has_handover && S.handover.actor == S.actor("m") && S.handover_yaw == -90.0f));
    CHECK(S.handover.p == glm::vec3(1.0f, 0.2f, 2.0f));
}

TEST_CASE("story: the player turns in place - `act t turn <yaw> [<s>]` - and walks on the new way", "[story][scene]") {
    // (2026-12-14, agent "sceneturn")
    const Seq S = parse("scene t\nlength 30\nshot 0\n key 0 pos 0 1 0 look 0 1 1\n"
                        "actor m mark at 0 0 0\n"
                        "actor r player at @m 0 0 0 yaw 0\n"
                        " act 1 stand @m 0 0 0 yaw -90\n act 2 walk 2 2\n act 5 turn 180\n act 8 walk 1 1.2\n act 10 turn 90 0.6\n");
    for (const auto& e : S.errors) WARN(e);
    REQUIRE(S.errors.empty());
    const Actor& R = S.actors[size_t(S.actor("r"))];
    // the default time: 0.45 s and 0.55 s more per 90 degrees (here 90: -90 -> 180)
    const Act* t5 = nullptr;
    for (const Act& X : R.acts) if (X.what == "turn" && X.t == 5.0f) t5 = &X;
    REQUIRE(t5);
    CHECK_THAT(turn_time(*t5, -90.0f), WithinAbs(1.0, 1e-4));
    // turning: from the place's yaw (-90), standing still, no leg yet
    Stance z = stance_at(R, 5.5f);
    CHECK((z.mode == 2 && z.turn == t5 && z.turn_from_own && z.turn_from_deg == -90.0f && z.legs.empty()));
    CHECK_THAT(z.turn_u, WithinAbs(0.5, 1e-4));
    CHECK(z.speed == 0.0f);
    // turned: a leg along 180 - the walk after it goes there; the walk before stays along the place's yaw
    z = stance_at(R, 9.5f);
    CHECK((z.turn == nullptr && z.legs.size() == 1 && z.legs[0].yaw_deg == 180.0f));
    CHECK_THAT(z.walked, WithinAbs(2.0, 1e-4));
    CHECK_THAT(z.legs[0].walked, WithinAbs(1.0, 1e-4));
    // a second turn, its own seconds, from the turned yaw
    z = stance_at(R, 10.3f);
    CHECK((z.turn && !z.turn_from_own && z.turn_from_deg == 180.0f));
    CHECK_THAT(z.turn_u, WithinAbs(0.5, 1e-4));
    CHECK(stance_at(R, 11.0f).legs.size() == 2);
}

TEST_CASE("story: the player gets up from his seat and steps out to a place", "[story][scene]") {
    // (2026-12-13, agent "scenewalk": `act t stand_up [<s>]`, `act t step_out <place> [yaw <deg>] [<s>]`)
    const Seq S = parse("scene t\nlength 30\nshot 0\n key 0 pos 0 1 0 look 0 1 1\n"
                        "actor m mark at 0 0 0\n"
                        "actor r player at @m 0.8 1 0.6 yaw 14\n"
                        " act 5 stand_up\n act 8 step_out @m 0 0.5 -3 yaw 90 2\n act 11 walk 2 2\n act 20 stand_up 1.0\n");
    for (const auto& e : S.errors) WARN(e);
    REQUIRE(S.errors.empty());
    const Actor& R = S.actors[size_t(S.actor("r"))];
    // seated before, rising over the default 1.2 s, then standing where he rose
    CHECK((stance_at(R, 4.9f).mode == 0 && !stance_at(R, 4.9f).rising));
    const Stance up = stance_at(R, 5.6f);
    CHECK((up.mode == 0 && up.rising));
    CHECK_THAT(up.rise_u, WithinAbs(0.6 / kStandUpTime, 1e-4));
    const Stance stood = stance_at(R, 6.5f);
    CHECK((stood.mode == 2 && stood.rose && !stood.rising && stood.at == nullptr));      // (from the actor's own seat)
    // stepping out over its 2 s: from there, to the place, then standing at it (and a walk goes on from it)
    const Stance mid = stance_at(R, 9.0f);
    REQUIRE((mid.mode == 2 && mid.step && mid.from));
    CHECK_THAT(mid.step_u, WithinAbs(0.5, 1e-4));
    CHECK((mid.from->rose && mid.from->step == nullptr));
    CHECK(mid.step->has_yaw);
    CHECK(mid.step->yaw == 90.0f);
    const Stance there = stance_at(R, 10.5f);
    CHECK((there.mode == 2 && !there.step && !there.rose && there.at && there.at->what == "step_out"));
    CHECK_THAT(stance_at(R, 14.0f).walked, WithinAbs(2.0, 1e-4));
    // a stand_up on his feet changes nothing
    CHECK((stance_at(R, 20.5f).mode == 2 && !stance_at(R, 20.5f).rising));
    CHECK(step_out_time(*mid.step) == 2.0f);       // (step_out's own seconds read as its time)
}

TEST_CASE("story: a recorded motion ends at its place and he stands there", "[story]") {
    // (2026-12-25: `act t take <clip> <place> [yaw <deg>] <s>`)
    const Seq T = parse("scene t\nlength 20\nshot 0\n key 0 pos 0 1 0 look 0 1 1\nactor m mark at 5 0 0\nactor r player at 0 0 0\n act 2 take bag_off @m 1 0 0 yaw 90 6\n act 12 walk 2 2\n");
    CHECK(T.errors.empty());
    const Actor& R = T.actors[1];
    CHECK(take_at(R, 1.9f) == nullptr);
    REQUIRE(take_at(R, 5.0f) != nullptr);
    CHECK((take_at(R, 5.0f)->word == "bag_off" && take_at(R, 5.0f)->a == 6.0f));
    CHECK(take_at(R, 8.1f) == nullptr);
    CHECK((stance_at(R, 5.0f).mode == 2 && stance_at(R, 9.0f).mode == 2 && stance_at(R, 9.0f).at->what == "take"));
    CHECK(stance_at(R, 13.0f).walked > 0.5f);
    CHECK(!parse("scene t\nlength 9\nshot 0\n key 0 pos 0 1 0 look 0 1 1\nactor r player at 0 0 0\n act 1 take bag_off 1 0 0\n").errors.empty());      // (its seconds are needed)
}

TEST_CASE("story: he carries the duffel, puts it down at a place and picks it up again", "[story][duffel]") {
    // (2026-12-13, agent "duffel": `act t carry duffel`, `act t put_down <place> [yaw <deg>] [<s>]`, `act t pick_up [<s>]`)
    const Seq S = parse("scene t\nlength 40\nshot 0\n key 0 pos 0 1 0 look 0 1 1\n"
                        "actor m mark at 0 0 0\n"
                        "actor r player at @m 0 0 0\n act 1 stand @m 0 0 0\n"
                        " act 2 carry duffel\n act 5 put_down @m 0.35 0 0.1 yaw 30\n act 10 pick_up\n act 20 put_down 1 2 3 2.0\n act 30 pick_up 1.0\n");
    for (const auto& e : S.errors) WARN(e);
    REQUIRE(S.errors.empty());
    const Actor& R = S.actors[size_t(S.actor("r"))];
    CHECK(carry_at(R, 1.5f).phase == Carry::None);
    CHECK(carry_at(R, 3.0f).phase == Carry::InHand);
    const Carry pd = carry_at(R, 5.9f);
    REQUIRE(pd.phase == Carry::PuttingDown);
    CHECK_THAT(pd.u, WithinAbs(0.9 / kPutDownTime, 1e-4));
    REQUIRE(pd.put);
    CHECK((pd.put->has_at && pd.put->has_yaw && pd.put->yaw == 30.0f && pd.put->at.actor == S.actor("m")));
    CHECK(carry_at(R, 8.0f).phase == Carry::Down);
    CHECK(carry_at(R, 10.8f).phase == Carry::PickingUp);
    CHECK(carry_at(R, 12.0f).phase == Carry::InHand);
    const Carry d2 = carry_at(R, 21.0f);
    CHECK((d2.phase == Carry::PuttingDown && put_down_time(*d2.put) == 2.0f));
    CHECK(carry_at(R, 30.5f).phase == Carry::PickingUp);
    CHECK(carry_at(R, 31.1f).phase == Carry::InHand);
    // out of order: nothing to pick up, nothing to put down
    const Seq O = parse("scene t\nlength 10\nshot 0\n key 0 pos 0 1 0 look 0 1 1\nactor r player at 0 0 0\n act 1 pick_up\n act 2 put_down 0 0 0\n");
    REQUIRE(O.errors.empty());
    CHECK(carry_at(O.actors[0], 5.0f).phase == Carry::None);
    // what is not a bag is refused
    CHECK(!parse("scene t\nlength 10\nshot 0\n key 0 pos 0 1 0 look 0 1 1\nactor r player at 0 0 0\n act 1 carry piano\n").errors.empty());
    CHECK(!parse("scene t\nlength 10\nshot 0\n key 0 pos 0 1 0 look 0 1 1\nactor r player at 0 0 0\n act 1 carry duffel up\n").errors.empty());
    CHECK(carry_at(R, 3.0f).hand == 1);                               // (right when not said)
    // (duffel4) the left hand; switching hands over 0.8 s (or its own seconds); the hand kept through a put-down and pick-up
    const Seq L = parse("scene t\nlength 40\nshot 0\n key 0 pos 0 1 0 look 0 1 1\nactor r player at 0 0 0\n act 0.5 stand 0 0 0\n"
                        " act 1 carry duffel left\n act 4 switch_hands\n act 8 switch_hands 1.5\n act 12 put_down 0.4 0 0\n act 16 pick_up\n");
    for (const auto& e : L.errors) WARN(e);
    REQUIRE(L.errors.empty());
    const Actor& LR = L.actors[0];
    CHECK((carry_at(LR, 2.0f).hand == 0 && carry_at(LR, 2.0f).sw < 0.0f));
    const Carry s1 = carry_at(LR, 4.4f);
    CHECK((s1.hand == 1 && s1.phase == Carry::InHand));
    CHECK_THAT(s1.sw, WithinAbs(0.4 / kSwitchTime, 1e-4));
    CHECK((carry_at(LR, 5.0f).hand == 1 && carry_at(LR, 5.0f).sw < 0.0f));
    CHECK_THAT(carry_at(LR, 8.75f).sw, WithinAbs(0.5, 1e-4));
    CHECK(carry_at(LR, 10.0f).hand == 0);
    CHECK((carry_at(LR, 14.0f).phase == Carry::Down && carry_at(LR, 14.0f).hand == 0));
    CHECK((carry_at(LR, 18.0f).phase == Carry::InHand && carry_at(LR, 18.0f).hand == 0));
}

TEST_CASE("story: the player actor changes seats, stands and walks on cue", "[story]") {
    const Seq S = parse("scene t\nlength 30\nshot 0\n key 0 pos 0 1 0 look 0 1 1\n"
                        "actor m mark at 0 0 0\nactor b bus path 0 0 0 0 0 50 speed 5\n"
                        "actor r player at @b 0.8 1 0.6 yaw 14\n"
                        " act 5 seat @m 1 1 1 yaw 20\n act 10 stand @m 3.5 0.2 0 yaw -90\n act 12 walk 6 5\n act 20 walk 3 3\n");
    for (const auto& e : S.errors) WARN(e);
    REQUIRE(S.errors.empty());
    const Actor& R = S.actors[size_t(S.actor("r"))];
    CHECK((stance_at(R, 1.0f).mode == 0 && stance_at(R, 1.0f).at == nullptr));
    const Stance s1 = stance_at(R, 6.0f);
    REQUIRE((s1.mode == 1 && s1.at));
    CHECK((s1.at->at.actor == S.actor("m") && s1.at->has_yaw && s1.at->yaw == 20.0f));
    const Stance s2 = stance_at(R, 11.0f);
    REQUIRE((s2.mode == 2 && s2.at));
    CHECK((s2.at->yaw == -90.0f && s2.walked == 0.0f && s2.speed == 0.0f));
    // the walk: all of its metres at its end, none before, a start and a stop that are not at once
    CHECK_THAT(stance_at(R, 17.0f).walked, WithinAbs(6.0, 1e-4));
    CHECK(stance_at(R, 17.5f).speed == 0.0f);
    const Stance mid = stance_at(R, 14.5f);
    CHECK_THAT(mid.walked, WithinAbs(3.0, 1e-3));                   // half way at half time
    CHECK_THAT(mid.speed, WithinAbs(6.0 / (5.0 - kWalkEase), 1e-4));
    CHECK((stance_at(R, 12.2f).speed > 0.0f && stance_at(R, 12.2f).speed < mid.speed));
    float prev = 0.0f; bool grows = true;
    for (float t = 12.0f; t <= 17.0f; t += 0.05f) { const float w = stance_at(R, t).walked; grows = grows && w >= prev - 1e-5f; prev = w; }
    CHECK(grows);
    CHECK_THAT(stance_at(R, 24.0f).walked, WithinAbs(9.0, 1e-4));  // a second walk goes on from where the first ended
    // the intro: Ritler stands at the tower in part 2 and the scene hands him over before its door
    const Seq I = parse(read("levels/city/story/intro.seq"));
    REQUIRE(I.actor("ritler") >= 0);
    const Actor& IR = I.actors[size_t(I.actor("ritler"))];
    CHECK(stance_at(IR, 20.0f).mode == 0);
    CHECK(stance_at(IR, 45.0f).mode == 2);
    CHECK(stance_at(IR, 70.0f).walked > 3.0f);                    // (across the forecourt, in through the doors, up to the lift: three walks)
    CHECK(stance_at(IR, 81.0f).at != stance_at(IR, 74.0f).at);
    CHECK(I.has_handover);
    CHECK(env_now(I, 55.0f).rain > 0.5f);                            // the flashback: rain at night
    CHECK(env_now(I, 55.0f).hour > 22.0f);
    CHECK(env_now(I, 70.0f).dry);
    glm::vec3 c;
    CHECK(fade_level(I, 45.0f, c) == 0.0f);                          // the dip to black before the tower is over
    CHECK(fade_level(I, 48.4f, c) > 0.99f);                          // white into the flashback
}

TEST_CASE("story: a shot's own colour grade (shot .. grade <temp> <sat> <split>)", "[story]") {
    const Seq S = parse("scene t\nlength 10\nshot 0\n key 0 pos 0 1 0 look 0 1 1\nshot 5 fill 0.4 grade 0.25 1.15 0.6\n key 5 pos 0 1 0 look 0 1 1\n");
    for (const auto& e : S.errors) WARN(e);
    REQUIRE(S.errors.empty());
    REQUIRE(S.shots.size() == 2);
    CHECK(!S.shots[0].has_grade);
    CHECK(S.shots[1].has_grade);
    CHECK(S.shots[1].grade_temp == 0.25f);
    CHECK(S.shots[1].grade_sat == 1.15f);
    CHECK(S.shots[1].grade_split == 0.6f);
    CHECK(S.shots[1].fill == 0.4f);
    // out of range or short: an error
    CHECK(!parse("scene t\nlength 10\nshot 0 grade 2 1 0.5\n key 0 pos 0 1 0 look 0 1 1\n").errors.empty());
    CHECK(!parse("scene t\nlength 10\nshot 0 grade 0.2 1\n key 0 pos 0 1 0 look 0 1 1\n").errors.empty());
    // the intro's rocket shot has one
    const Seq I = parse(read("levels/city/story/intro.seq"));
    bool rocket = false;
    for (const Shot& H : I.shots) if (H.t == 33.4f) rocket = H.has_grade;
    CHECK(rocket);
}

TEST_CASE("story: `walk .. moving` starts at his pace (a cut on the move); the intro's walks are in motion at their cuts", "[story]") {
    const Seq S = parse("scene t\nlength 30\nshot 0\n key 0 pos 0 1 0 look 0 1 1\nactor r player at 0 0 0\n"
                        " act 1 stand 0 0 0\n act 2 walk 6 4 moving\n");
    for (const auto& e : S.errors) WARN(e);
    REQUIRE(S.errors.empty());
    const Actor& R = S.actors[0];
    const float vc = 6.0f / (4.0f - 0.5f * kWalkEase);
    CHECK_THAT(stance_at(R, 2.0f).speed, WithinAbs(vc, 1e-4));        // at his pace from its first instant
    CHECK_THAT(stance_at(R, 2.0f).walked, WithinAbs(0.0, 1e-5));
    CHECK_THAT(stance_at(R, 3.0f).walked, WithinAbs(vc, 1e-4));
    CHECK_THAT(stance_at(R, 6.5f).walked, WithinAbs(6.0, 1e-4));       // all of it at the end, the stop eased
    CHECK(stance_at(R, 6.5f).speed == 0.0f);
    float prev = 0.0f; bool grows = true;
    for (float t = 2.0f; t <= 6.5f; t += 0.05f) { const float w = stance_at(R, t).walked; grows = grows && w >= prev - 1e-5f; prev = w; }
    CHECK(grows);
    // the intro (round 10, the owner: "Ritler starts from still position each new scene"): at every cut into a shot he
    // walks in, he is already walking in its first frame
    const Seq I = parse(read("levels/city/story/intro.seq"));
    REQUIRE(I.errors.empty());
    const Actor& IR = I.actors[size_t(I.actor("ritler"))];
    const auto buttons = place_cues(I, 79.0f, 81.1f);
    REQUIRE(buttons.size() == 2);
    CHECK((buttons[0].press && buttons[0].door == "lobby_call"));
    CHECK((buttons[1].press && buttons[1].door == "car_button_33"));
    int cuts = 0;
    for (const Shot& shot : I.shots)
        if (shot.t > buttons[0].t && shot.t <= buttons[1].t) ++cuts;
    CHECK(cuts == 1);
    CHECK(stance_at(IR, 80.21f).at != stance_at(IR, 80.19f).at);
    CHECK(stance_at(IR, 80.21f).speed == 0.0f);
    for (float cut : { 71.6f, 77.0f, 88.4f, 92.0f }) {
        INFO("cut " << cut);
        CHECK(stance_at(IR, cut + 0.001f).speed > 1.0f);
        CHECK(stance_at(IR, cut - 0.02f).speed > 1.0f);                // ... and was in the shot before
    }
    CHECK(stance_at(IR, 65.701f).speed > 1.0f);      // (the forecourt: at his pace from its first frame ...
    CHECK(stance_at(IR, 65.68f).speed == 0.0f);      // ... and never toward the lens before his face)
}

TEST_CASE("story: a place's lift and doors on cue (act lift / act door), in time order, each once", "[story]") {
    const Seq S = parse("scene t\nlength 30\nshot 0\n key 0 pos 0 1 0 look 0 1 1\n"
                        "actor m mark at 0 0 0\n act 9 door apartment_door open\n act 4 lift 3 0\n"
                        "actor r player at @m 0 0 0\n act 6 door lift_car close\n act 6.5 walk 2 2\n act 12 door floor_car open\n");
    for (const auto& e : S.errors) WARN(e);
    REQUIRE(S.errors.empty());
    const auto all = place_cues(S, -1.0f, 30.0f);
    REQUIRE(all.size() == 4);
    CHECK((all[0].lift && all[0].shaft == 3 && all[0].stop == 0 && all[0].t == 4.0f));
    CHECK((!all[1].lift && all[1].door == "lift_car" && !all[1].open));
    CHECK((all[2].door == "apartment_door" && all[2].open));
    CHECK((all[3].door == "floor_car" && all[3].open));
    // a frame's window takes what it has just passed, not what is due exactly at its start
    CHECK(place_cues(S, 4.0f, 6.0f).size() == 1);
    CHECK(place_cues(S, 3.9f, 4.0f).size() == 1);
    CHECK(place_cues(S, 12.0f, 20.0f).empty());
    // the walk between them is still a walk
    CHECK_THAT(stance_at(S.actors[size_t(S.actor("r"))], 9.0f).walked, WithinAbs(0.0, 1e-6));
    // bad lines are errors with their words
    CHECK(!parse("scene t\nlength 3\nshot 0\n key 0 pos 0 1 0 look 0 1 1\nactor m mark at 0 0 0\n act 1 door x ajar\n").errors.empty());
    CHECK(!parse("scene t\nlength 3\nshot 0\n key 0 pos 0 1 0 look 0 1 1\nactor m mark at 0 0 0\n act 1 lift 3\n").errors.empty());
}

TEST_CASE("story: a descent after the intro plays the General on leaving the lift once", "[story][tower]") {
    HotelArrival a;
    CHECK_FALSE(a.exit(1, true));
    CHECK_FALSE(a.exit(0, false));
    CHECK_FALSE(a.exit(-1, false));
    a.phase = HotelArrival::FreeWalk;
    for (int stop : {-1, 0, -1, 1, -1}) CHECK_FALSE(a.exit(stop, false));
    CHECK_FALSE(a.exit(0, true));
    CHECK_FALSE(a.exit(1, false));
    CHECK_FALSE(a.exit(-1, false));
    CHECK_FALSE(a.exit(1, true));
    CHECK_FALSE(a.exit(0, false));
    CHECK_FALSE(a.exit(0, false));
    CHECK(a.exit(-1, false));
    CHECK_FALSE(a.exit(1, true));
    CHECK_FALSE(a.exit(0, false));
    CHECK_FALSE(a.exit(-1, false));
    for (const auto* path : {"levels/city/story/general.seq", "levels/city/story/intro.seq"})
        CHECK(read(path).find("assets/story/steps_") == std::string::npos);
    const Seq seq = parse(read("levels/city/story/general.seq"));
    REQUIRE(seq.errors.empty());
    const auto voice = std::find_if(seq.cues.begin(), seq.cues.end(), [](const Cue& c) {
        return c.file == "assets/story/general_voice.ogg";
    });
    REQUIRE(voice != seq.cues.end());
    CHECK(voice->t >= 4.65f);
    CHECK(voice->t < 6.4f);
    CHECK(seq.shots.size() == 7);
    CHECK_FALSE(seq.boxes.empty());
    REQUIRE(seq.has_handover);
    REQUIRE(seq.actor("hotel") >= 0);
    CHECK(seq.handover.actor == seq.actor("hotel"));
    // On the runner outside the glass doors, facing the forecourt.
    CHECK(seq.handover.p == glm::vec3(-25.5f, 0.22f, 0.0f));
    CHECK(seq.handover_yaw == 90.0f);
    // Sample the shoulders through the entire hotel door track and fixed sidelights.
    for (const char* name : {"detail1", "detail2"}) {
        REQUIRE(seq.actor(name) >= 0);
        const auto& guard = seq.actors[seq.actor(name)];
        bool crossed = false;
        for (int tick = 80; tick <= 160; ++tick) {
            const auto stance = stance_at(guard, tick * .1f);
            REQUIRE(stance.at);
            auto p = stance.at->at.p;
            for (const auto& leg : stance.legs) {
                p.x += std::sin(glm::radians(leg.yaw_deg)) * leg.walked;
                p.z += std::cos(glm::radians(leg.yaw_deg)) * leg.walked;
            }
            if (std::abs(p.x + 29.1f) > .5f) continue;
            crossed = true;
            CHECK(std::abs(p.z) + .4f < 1.36f);
        }
        CHECK(crossed);
    }
}

TEST_CASE("story: the lizard's feet stand still while it walks over them, its legs hold together, its spine bends with the step", "[story]") {
    std::vector<LizardAct> acts;
    auto act = [&](float t, const char* w, float a, float b) { LizardAct x; x.t = t; x.what = w; x.a = a; x.b = b; acts.push_back(x); };
    act(0.5f, "walk", 0.16f, 3.0f);
    act(4.5f, "dart", 60.0f, 0.5f);
    Lizard L;
    auto flat = [](float, float) { return 0.0f; };
    float slid = 0.0f, gap = 0.0f, most = 0.0f, least = 0.0f, deepest = 1.0f; int steps[4] = {}; bool was_air[4] = {}, crossed = false;
    glm::vec3 was[4]{};
    for (float t = 0.0f; t < 6.0f; t += 1.0f / 240.0f) {
        lizard_step(L, acts, 1.0f / 240.0f, flat);
        const LizardPose P = lizard_pose(L, flat);
        for (int k = 0; k < 4; ++k) {
            const bool air = L.air[k] >= 0.0f;
            if (!air && !was_air[k] && t > 0.1f) slid = std::max(slid, glm::distance(was[k], L.foot[k]));
            if (air && !was_air[k]) ++steps[k];
            was[k] = L.foot[k]; was_air[k] = air;
            // the lower limb ends where the foot is, and starts where the upper one ends
            const glm::vec3 e1 = glm::vec3(P.part[liz::kLegFL + k] * glm::vec4(liz::knee(k) - liz::leg(k), 1.0f)), e2 = glm::vec3(P.part[liz::kShinFL + k][3]);
            const glm::vec3 w1 = glm::vec3(P.part[liz::kShinFL + k] * glm::vec4(liz::wrist(k) - liz::knee(k), 1.0f)), w2 = glm::vec3(P.part[liz::kFootFL + k][3]);
            gap = std::max(gap, std::max(glm::distance(e1, e2), glm::distance(w1, w2)));
            deepest = std::min(deepest, w2.y);
        }
        if (t < 4.0f) crossed = crossed || (L.air[0] >= 0.0f && L.air[1] >= 0.0f && L.air[0] < 0.75f && L.air[1] < 0.75f);
        most = std::max(most, L.bend); least = std::min(least, L.bend);
    }
    CHECK(slid < 1e-5f);
    CHECK(gap < 6e-4f);                         // (metres; a ball 5 mm across closes each joint)
    CHECK(deepest > 0.001f);
    CHECK_FALSE(crossed);                       // (walking: never both front feet off the ground)
    for (int k = 0; k < 4; ++k) CHECK(steps[k] >= 4);
    CHECK(most > glm::radians(8.0f)); CHECK(least < -glm::radians(8.0f));
}

TEST_CASE("story: the lizard's skin is one piece - the parts meet at every cut in every pose, and keep their girth", "[story]") {
    std::vector<LizardAct> acts;
    auto act = [&](float t, const char* w, float a, float b) { LizardAct x; x.t = t; x.what = w; x.a = a; x.b = b; acts.push_back(x); };
    act(0.2f, "walk", 0.1f, 1.5f); act(1.8f, "head", 35.0f, 0.1f); act(2.2f, "bob", 2.0f, 0.8f); act(3.2f, "dart", -100.0f, 0.5f);
    Lizard L; auto flat = [](float, float) { return 0.0f; };
    // a ring at each joint, given to the part on either side of it
    const int before[6] = { 1, 0, 2, 3, 4, 5 }, after[6] = { 0, 2, 3, 4, 5, 6 };      // (head | trunk | tail 1 .. 5)
    float gap = 0.0f, thin = 1.0f, jump = 0.0f;
    for (float t = 0.0f; t < 4.5f; t += 1.0f / 60.0f) {
        lizard_step(L, acts, 1.0f / 60.0f, flat);
        const LizardPose P = lizard_pose(L, flat);
        for (int c = 0; c < 6; ++c) {
            const glm::vec3 j = c == 0 ? liz::neck() : liz::tail(c - 1);
            std::vector<LizVertex> a, b, oa, ob;
            for (int q = 0; q < 8; ++q) {
                const float w = 0.785398f * float(q); const glm::vec3 n(std::sin(w), std::cos(w), 0.0f), p = j + n * 0.004f;
                a.push_back({ p - liz_skin_joint(before[c]), n }); b.push_back({ p - liz_skin_joint(after[c]), n });
            }
            lizard_skin(P, before[c], a, oa); lizard_skin(P, after[c], b, ob);
            const glm::mat4 A = P.part[liz_skin_part(before[c])], B = P.part[liz_skin_part(after[c])];
            const auto at = [](const glm::mat4& m, const LizVertex& v) { return glm::vec3(m * glm::vec4(v.p, 1.0f)); };
            for (size_t q = 0; q < 8; ++q) gap = std::max(gap, glm::distance(at(A, oa[q]), at(B, ob[q])));
            for (size_t q = 0; q < 4; ++q) thin = std::min(thin, glm::distance(at(A, oa[q]), at(A, oa[q + 4])) / 0.008f);
        }
        // along the whole animal: no step from one station to the next
        glm::vec3 was(0.0f);
        for (int i = 0; i <= 480; ++i) {
            const float z = (-0.09f + 0.28f * float(i) / 480.0f) * liz::kS;
            const glm::vec3 p = glm::vec3(lizard_station(P, z) * glm::vec4(0.0f, 0.010f, z, 1.0f));
            if (i) jump = std::max(jump, glm::distance(p, was));
            was = p;
        }
    }
    CHECK(gap < 5e-6f);
    CHECK(thin > 0.80f);                        // (a joint bent hard keeps four fifths of its girth)
    CHECK(jump < 0.0015f);                      // (stations half a millimetre apart)
}

TEST_CASE("story: `act t lie` puts somebody on the ground from then on; the intro's bus passes the lizard's stone in one shot", "[story]") {
    const Seq S = parse("scene t\nlength 9\nshot 0\n key 0 pos 0 1 0 look 0 1 1\nactor p passenger at 0 0 0\n act 1 stand 0 0 0\n act 2 walk 2 1\n act 4 scared\n act 5 lie 1 0 2 yaw 60\n");
    REQUIRE(S.errors.empty());
    const Actor& A = S.actors[0];
    CHECK_FALSE(stance_at(A, 4.5f).lying);
    CHECK(stance_at(A, 4.5f).mode == 2);
    const Stance z = stance_at(A, 6.0f);
    CHECK((z.lying && z.mode == 1));
    REQUIRE(z.at);
    CHECK(z.at->at.p == glm::vec3(1.0f, 0.0f, 2.0f));
    CHECK_FALSE(parse("scene t\nlength 9\nshot 0\n key 0 pos 0 1 0 look 0 1 1\nactor p passenger at 0 0 0\n act 1 lie\n").errors.empty());
    // the intro: one shot from the start to the cut into the bus; by then the bus of that shot is past the stone, and the one the
    // passengers ride in goes on from where it is
    const Seq I = parse(read("levels/city/story/intro.seq"));
    REQUIRE(I.errors.empty());
    REQUIRE(I.shots.size() > 2);
    CHECK((I.shots[0].t == 0.0f && I.shots[1].t == 15.8f));
    REQUIRE(I.actor("busa") >= 0);
    const Actor& B = I.actors[size_t(I.actor("busa"))];
    const float passes = B.start + (151440.0f - B.road_s0) / B.speed;
    CHECK((passes > 14.5f && passes < 15.7f));
    REQUIRE(I.actor("laura") >= 0);
    CHECK(stance_at(I.actors[size_t(I.actor("laura"))], 60.0f).lying);
}
